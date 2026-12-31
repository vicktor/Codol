export const FLASH = 32 * 1024 * 1024, OWNER = 0x632000, CONFIG = 0x610000
const encoder = new TextEncoder()
const images = [['bootloader.bin',0,0x8000],['partition-table.bin',0x8000,4096],['codol_175.bin',0x10000,0x600000]]
export function check(value, message) {
    if (!value) throw new Error(message)
}
export async function hash(bytes) {
    const digest = new Uint8Array(await crypto.subtle.digest('SHA-256',bytes))
    return Array.from(digest, n=>n.toString(16).padStart(2,'0')).join('')
}
export async function kit(manifest, read) {
    check(manifest.board === 'ESP32-S3-Touch-AMOLED-1.75C' &&
        /^[1-9]\d{0,17}$/.test(manifest.version) && manifest.files.length === 3,'Kit incompatible')
    const result = []
    for (const [i,[name,address,limit]] of images.entries()) {
        const f = manifest.files[i]
        check(f.name===name && f.address===address && f.bytes>0 && f.bytes<=limit,'Particiones incorrectas')
        const data = await read(name)
        check(data.byteLength===f.bytes && await hash(data)===f.sha256,'Descarga dañada')
        if (i!==1) check(data[0]===0xe9 && data[12]===9 && data[13]===0,'Imagen para otro chip')
        else check(data[0]===0xaa && data[1]===0x50,'Tabla no válida')
        if (i===2) {
            const field = (i,n)=>new TextDecoder().decode(data.slice(i,i+n)).split('\0')[0]
            check(field(80,32)==='codol_175' && field(48,32)===manifest.version,'Versión incompatible')
        }
        result.push({address,data})
    }
    return result
}
export async function inspect(loader) {
    check(loader.chip?.CHIP_NAME==='ESP32-S3' && !loader.secureDownloadMode && loader.IS_STUB,
          'Se necesita una ESP32-S3 compatible')
    const info=await loader.getSecurityInfo()
    check(info.flashCryptCnt===0 && info.parsedFlags.SECURE_BOOT_EN===false &&
        info.parsedFlags.SECURE_DOWNLOAD_ENABLE===false,'La placa está protegida')
    check(await loader.detectFlashSize()==='32MB','Se necesitan 32 MB de flash')
}
export async function backup(loader, report) {
    await inspect(loader)
    const all=new Uint8Array(FLASH)
    const step=256*1024
    for (let addr=0;addr<FLASH;addr+=step) {
        const bytes=await loader.readFlash(addr,step)
        check(bytes instanceof Uint8Array && bytes.length===step,'Copia incompleta')
        all.set(bytes,addr)
        report((addr+step)/FLASH)
    }
    return all
}
export async function ownerData(raw) {
    check(raw.length===65 && raw[0]===4,'Selecciona la clave pública propietario.x963')
    await crypto.subtle.importKey('raw',raw,{name:'ECDSA',namedCurve:'P-256'},false,['verify'])
    const bytes=new Uint8Array(4096).fill(255)
    bytes.set(raw)
    return bytes
}
export function config(ssid, password, url, token) {
    const bytes=new Uint8Array(4096).fill(255)
    bytes.fill(0,0,430)
    function field(offset,size,text,min) {
        const v=encoder.encode(text)
        check(v.length>=min && v.length<size && !/[\0\r\n]/.test(text),'Revisa el tamaño de los datos Wi-Fi o de vinculación')
        bytes.set(v,offset)
    }
    check(/^https:\/\/[a-zA-Z0-9.-]+(:[0-9]{1,5})?(\/[a-zA-Z0-9._~-]+)*\/voice$/.test(url) &&
        /^[a-zA-Z0-9_-]{43}$/.test(token) && !/^(sk-|aiza|aq\.|emp_|emps_)/i.test(token),'Acceso no válido')
    field(0,9,'CODOL175',8)
    field(8,33,ssid,1)
    field(41,64,password,8)
    field(105,192,url,15)
    field(297,129,token,32)
    let crc=-1
    for (const byte of bytes.subarray(0,426)) {
        crc ^= byte
        for(let i=0;i<8;i++) crc=(crc>>>1)^((crc&1)?0xedb88320:0)
    }
    new DataView(bytes.buffer).setUint32(426,~crc,true)
    crypto.getRandomValues(bytes.subarray(430,446))
    return bytes
}
export async function flash(loader, files, owner, configuration, progress) {
    await inspect(loader)
    const fileArray=files.slice()
    if (configuration) fileArray.push({address:CONFIG,data:configuration})
    fileArray.push({address:0x630000,data:new Uint8Array(8192).fill(255)})
    if(owner) fileArray.push({address:OWNER,data:owner})
    await loader.writeFlash({fileArray,flashMode:'keep',flashFreq:'keep',flashSize:'keep',
        eraseAll:false,compress:true,reportProgress:(i,n,total)=>progress((i+n/total)/fileArray.length)})
    await loader.after('hard_reset')
}
