/* Còdol 1.75C. Owner-authenticated local OTA over an untrusted transport.
 * USB provisions a P-256 public key. An upload cannot replace that key,
 * select a partition or change the device's bootloader or partition table. */
#include "ota175.h"
#include <string.h>
#include "esp_image_format.h"
#include "esp_partition.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/sha256.h"

#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "Còdol OTA requires bootloader rollback"
#endif

enum {
    SIGNATURE_BYTES=64, KEY_BYTES=65, SLOT_BYTES=6*1024*1024,
    DESC_OFFSET=sizeof(esp_image_header_t)+sizeof(esp_image_segment_header_t),
    PREFIX_BYTES=DESC_OFFSET+sizeof(esp_app_desc_t)
};
typedef struct {
    const esp_partition_t *target;
    esp_ota_handle_t handle;
    mbedtls_sha256_context sha;
    uint8_t signature[SIGNATURE_BYTES], key[KEY_BYTES], prefix[PREFIX_BYTES];
    size_t expected,received,erased;
    bool writing,staged;
    char version[32];
} upgrade_t;
static upgrade_t ota;

bool ota175_trial(void) {
    esp_ota_img_states_t state;
    const esp_partition_t *run=esp_ota_get_running_partition();
    return run && run->subtype!=ESP_PARTITION_SUBTYPE_APP_FACTORY &&
           esp_ota_get_state_partition(run,&state)==ESP_OK &&
           state==ESP_OTA_IMG_PENDING_VERIFY;
}

esp_err_t ota175_confirm_boot(void) {
    return ota175_trial() ? esp_ota_mark_app_valid_cancel_rollback() : ESP_OK;
}

void ota175_cancel(void) {
    if(ota.writing) (void)esp_ota_abort(ota.handle);
    if(ota.target) mbedtls_sha256_free(&ota.sha);
    memset(&ota,0,sizeof ota);
}

static esp_err_t failed(esp_err_t error) {
    ota175_cancel();
    return error;
}

esp_err_t ota175_begin(size_t total) {
    if(ota.target || ota175_trial()) return ESP_ERR_INVALID_STATE;
    if(total<SIGNATURE_BYTES+PREFIX_BYTES+ESP_IMAGE_HASH_LEN+16 ||
       total>SIGNATURE_BYTES+SLOT_BYTES || total%16!=0) return ESP_ERR_INVALID_SIZE;
    const esp_partition_t *owner=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x41,"ota_owner");
    if(!owner || esp_partition_read(owner,0,ota.key,KEY_BYTES)!=ESP_OK || ota.key[0]!=4)
        return ESP_ERR_NOT_FOUND;
    const esp_partition_t *slot=esp_ota_get_next_update_partition(NULL);
    if(!slot || slot==esp_ota_get_running_partition() || slot->size!=SLOT_BYTES ||
       (slot->subtype!=ESP_PARTITION_SUBTYPE_APP_OTA_0 &&
        slot->subtype!=ESP_PARTITION_SUBTYPE_APP_OTA_1)) return ESP_ERR_INVALID_STATE;
    ota.target=slot;
    ota.expected=total;
    mbedtls_sha256_init(&ota.sha);
    if(mbedtls_sha256_starts(&ota.sha,0)!=0) return failed(ESP_FAIL);
    return ESP_OK;
}

/* Only canonical, positive, decimal build numbers. No suffixes or overflow. */
static uint64_t build_number(const char version[32]) {
    uint64_t value=0;
    for(unsigned i=0;i<19;++i) {
        char c=version[i];
        if(!c) return value;
        if(c<'0' || c>'9' || (!i && c=='0')) return 0;
        value=value*10+(unsigned)(c-'0');
    }
    return 0;
}

/* Reject obvious mistakes before any flash erase. Copy the packed wire data
 * into aligned structures. The version is private until the signature passes. */
static bool compatible(void) {
    esp_image_header_t image;
    esp_image_segment_header_t segment;
    esp_app_desc_t desc;
    memcpy(&image,ota.prefix,sizeof image);
    memcpy(&segment,ota.prefix+sizeof image,sizeof segment);
    memcpy(&desc,ota.prefix+DESC_OFFSET,sizeof desc);
    uint64_t running=build_number(esp_app_get_description()->version);
    if(image.magic!=ESP_IMAGE_HEADER_MAGIC || image.chip_id!=ESP_CHIP_ID_ESP32S3 ||
       image.hash_appended!=1 || !image.segment_count || image.segment_count>ESP_IMAGE_MAX_SEGMENTS ||
       segment.data_len<sizeof desc || segment.data_len>ota.expected-SIGNATURE_BYTES-DESC_OFFSET ||
       desc.magic_word!=ESP_APP_DESC_MAGIC_WORD ||
       memcmp(desc.project_name,"codol_175",sizeof "codol_175") ||
       !running || build_number(desc.version)<running) return false;
    memcpy(ota.version,desc.version,sizeof ota.version);
    return true;
}

esp_err_t ota175_write(const uint8_t *buf,size_t len) {
    if(!ota.target || ota.staged) return ESP_ERR_INVALID_STATE;
    if(!buf || !len || len>ota.expected-ota.received) return failed(ESP_ERR_INVALID_SIZE);
    if(ota.received<SIGNATURE_BYTES) {
        size_t take=SIGNATURE_BYTES-ota.received;
        if(take>len) take=len;
        memcpy(ota.signature+ota.received,buf,take);
        buf+=take;
        len-=take;
        ota.received+=take;
        if(!len) return ESP_OK;
    }
    if(mbedtls_sha256_update(&ota.sha,buf,len)!=0) return failed(ESP_FAIL);
    size_t offset=ota.received-SIGNATURE_BYTES;
    if(offset<PREFIX_BYTES) {
        size_t take=PREFIX_BYTES-offset;
        if(take>len) take=len;
        memcpy(ota.prefix+offset,buf,take);
        buf+=take;
        len-=take;
        ota.received+=take;
        offset+=take;
        if(offset<PREFIX_BYTES) return ESP_OK;
        if(!compatible()) return failed(ESP_ERR_OTA_VALIDATE_FAILED);
        /* Start at offset zero with a manually erased partition. IDF 5.4.2
         * forbids OTA_WITH_SEQUENTIAL_WRITES with write_with_offset. Erase
         * only as each chunk arrives so unplugging USB can stop the job. */
        esp_err_t err=esp_ota_resume(ota.target,0,0,&ota.handle);
        if(err!=ESP_OK) return failed(err);
        ota.writing=true;
    }
    /* Leave the first 288 bytes erased. Even an interrupted or unsigned
     * upload must never leave a bootable app in the fallback slot. */
    if(len) {
        while(ota.erased<offset+len) {
            size_t sector=ota.target->erase_size;
            esp_err_t erase=esp_partition_erase_range(ota.target,ota.erased,sector);
            if(erase!=ESP_OK) return failed(erase);
            ota.erased+=sector;
        }
        esp_err_t err=esp_ota_write_with_offset(ota.handle,buf,len,offset);
        if(err!=ESP_OK) return failed(err);
        ota.received+=len;
    }
    return ESP_OK;
}

static bool authenticate(void) {
    uint8_t hash[32];
    mbedtls_ecp_group group;
    mbedtls_ecp_point pub;
    mbedtls_mpi r,s;
    mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point_init(&pub);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    bool ok=mbedtls_sha256_finish(&ota.sha,hash)==0 &&
            mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1)==0 &&
            mbedtls_ecp_point_read_binary(&group,&pub,ota.key,sizeof ota.key)==0 &&
            mbedtls_ecp_check_pubkey(&group,&pub)==0 &&
            mbedtls_mpi_read_binary(&r,ota.signature,32)==0 &&
            mbedtls_mpi_read_binary(&s,ota.signature+32,32)==0 &&
            mbedtls_ecdsa_verify(&group,hash,sizeof hash,&pub,&r,&s)==0;
    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&s);
    mbedtls_ecp_point_free(&pub);
    mbedtls_ecp_group_free(&group);
    return ok;
}

esp_err_t ota175_finish(void) {
    if(!ota.target || ota.staged) return ESP_ERR_INVALID_STATE;
    if(!ota.writing || ota.received!=ota.expected) return failed(ESP_ERR_INVALID_SIZE);
    if(!authenticate()) return failed(ESP_ERR_OTA_VALIDATE_FAILED);
    esp_err_t err=esp_ota_write_with_offset(ota.handle,ota.prefix,sizeof ota.prefix,0);
    if(err!=ESP_OK) return failed(err);
    err=esp_ota_end(ota.handle); /* verifies ESP checksum and appended SHA-256 */
    ota.writing=false; /* esp_ota_end consumed the handle, even on failure */
    if(err!=ESP_OK) return failed(err);
    esp_partition_pos_t pos={.offset=ota.target->address,.size=ota.target->size};
    esp_image_metadata_t meta;
    if(esp_image_get_metadata(&pos,&meta)!=ESP_OK || meta.image_len!=ota.expected-SIGNATURE_BYTES)
        return failed(ESP_ERR_OTA_VALIDATE_FAILED);
    ota.staged=true;
    return ESP_OK;
}

const char *ota175_version(void) { return ota.staged ? ota.version : ""; }

esp_err_t ota175_install(void) {
    if(!ota.staged) return ESP_ERR_INVALID_STATE;
    esp_err_t err=esp_ota_set_boot_partition(ota.target);
    ota175_cancel();
    return err;
}
