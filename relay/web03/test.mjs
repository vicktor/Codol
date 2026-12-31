import test from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {webcrypto} from 'node:crypto'
import {backup, config, flash, hash, inspect, kit, ownerData, FLASH, CONFIG, OWNER} from './core.mjs'
if (!globalThis.crypto) globalThis.crypto=webcrypto

function fake() {
    return {
        chip:{CHIP_NAME:'ESP32-S3'}, IS_STUB:true,
        async getSecurityInfo(){return {flashCryptCnt:0, parsedFlags:{SECURE_BOOT_EN:false,SECURE_DOWNLOAD_ENABLE:false}}},
        async detectFlashSize(){return '32MB'},
        async readFlash(addr,n){return new Uint8Array(n).fill(addr>>>18)},
        async writeFlash(options){this.written=options},
        async after(mode){this.mode=mode}
    }
}
test('Only a matching unprotected board can be programmed', async()=>{
    for(const prop of [{chip:{CHIP_NAME:'ESP32'}},{secureDownloadMode:true},{IS_STUB:false},
        {detectFlashSize:async()=>'16MB'},{getSecurityInfo:async()=>({flashCryptCnt:1})}]) {
        const device=Object.assign(fake(),prop)
        await assert.rejects(inspect(device))
        await assert.rejects(flash(device,[],null,null,()=>{}))
        assert.equal(device.written,undefined)
    }
    const short=fake()
    short.readFlash=async()=>new Uint8Array(0)
    await assert.rejects(backup(short,()=>{}))
})
test('Full backup, three images, owner, boot selector, no mass erase',async()=>{
    const device=fake()
    const bytes=await backup(device,()=>{})
    assert.equal(bytes.length,FLASH)
    assert.equal(bytes.at(-1),127)
    const pair = await crypto.subtle.generateKey({name:'ECDSA',namedCurve:'P-256'},true,['sign','verify'])
    const raw = new Uint8Array(await crypto.subtle.exportKey('raw',pair.publicKey))
    const owner=await ownerData(raw)
    assert.ok(owner.subarray(65).every(v=>v===255))
    await assert.rejects(ownerData(new Uint8Array(65)))
    const files=[0,0x8000,0x10000].map(address=>({address,data:new Uint8Array(16)}))
    await flash(device,files,owner,new Uint8Array(4096),()=>{})
    assert.equal(device.mode,'hard_reset')
    assert.equal(device.written.eraseAll,false)
    assert.deepEqual(device.written.fileArray.map(f=>f.address),[0,0x8000,0x10000,CONFIG,0x630000,OWNER])
    await flash(device,files,null,null,()=>{})
    assert.deepEqual(device.written.fileArray.map(f=>f.address),[0,0x8000,0x10000,0x630000])
})
test('Wi-Fi config matches instalar.py including CRC and field padding', ()=>{
    const args=['Còdol','wifi-test-only','https://test.invalid/api/voice','x'.repeat(43)]
    const expected=execFileSync('python3',['-B','-c',
        'import sys;from instalar import voice_config;sys.stdout.buffer.write(voice_config(*sys.argv[1:]))',...args],
        {cwd:new URL('../../amoled175/',import.meta.url)})
    const actual=Buffer.from(config(...args))
    assert.deepEqual(actual.subarray(0,430),expected.subarray(0,430))
    assert.deepEqual(actual.subarray(446),expected.subarray(446))
    assert.notDeepEqual(actual.subarray(430,446),expected.subarray(430,446))
    assert.throws(()=>config('test','short',args[2],args[3]))
    assert.throws(()=>config(args[0],args[1],args[2],'sk-'+'a'.repeat(40)))
})
test('Reject wrong boards, offsets, image version or modified binary',async()=>{
    const manifest={board:'ESP32-S3-Touch-AMOLED-1.75C',version:'73',files:[]}
    const images={}
    for(const [name,address] of [['bootloader.bin',0],['partition-table.bin',32768],['codol_175.bin',65536]]) {
        const image=images[name]=new Uint8Array(160)
        image[0]=0xe9;image[12]=9
        if(address===32768) image.set([0xaa,0x50])
        image.set(new TextEncoder().encode('73'),48)
        image.set(new TextEncoder().encode('codol_175'),80)
        manifest.files.push({name,address,bytes:160,sha256:await hash(image)})
    }
    const read=name=>images[name]
    assert.equal((await kit(manifest,read)).length,3)
    await assert.rejects(kit({...manifest,board:'other'},read))
    await assert.rejects(kit({...manifest,version:'74'},read))
    manifest.files[2].address++
    await assert.rejects(kit(manifest,read))
    manifest.files[2].address--
    images['codol_175.bin'][150]++
    await assert.rejects(kit(manifest,read))
})
