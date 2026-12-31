import { ESPLoader, Transport } from 'espserial'
import { backup, check, config, flash, hash, kit, ownerData, CONFIG, OWNER } from './core.mjs'
const $ = id=>document.getElementById(id)
const base = new URL('../',location.href)
const progress = n=>document.querySelector('progress').value=n
const status = s=>$('status').textContent=s
const terminal={clean(){},write(){},writeLine(){}}
let loader,transport,dump,images,existing,serial,started=false
async function get(path, options={}) {
    const response=await fetch(path,{...options,cache:'no-store',credentials:'omit',redirect:'error'})
    check(response.ok,'No se pudo leer el kit o canjear la invitación.')
    return response
}
function step(n,label,info) {
    $('stage').textContent=n+' de 3 · '+label
    ;['start','copy','write'].forEach((id,i)=>{$(id).hidden=i+1!==n})
    status(info)
    progress(0)
}
async function disconnect() {
    try { if(transport) await transport.disconnect() } catch {}
    dump=null
    loader=transport=null
}
function bind(id, op) {
    $(id).onclick=async()=>{
        const field=$(id).closest('fieldset')
        field.disabled=true
        try { await op() }
        catch(e) {
            if (!started && (e.name==='AbortError' || e.safe)) {
                status(e.safe || 'Operación cancelada.')
            } else {
                status(started?'No se ha podido verificar la instalación. Conserva la copia. Si vinculaste la placa, revisa su acceso en Empremta.':
                    'Se ha detenido antes de escribir. Comprueba el modelo, la conexión USB, el kit y los datos de vinculación.')
                await disconnect()
                field.hidden=true
                $('reset').hidden=false
            }
        } finally {field.disabled=false}
    }
}
function requireInput(test, message) {
    if(!test) throw Object.assign(new Error(),{safe:message})
}
$('reset').onclick=()=>location.reload()
$('pair').onchange=()=>{$('fields').hidden=!$('pair').checked}
bind('connect',async()=>{
    requireInput($('model').checked,'Confirma el modelo exacto de la placa.')
    const port=await navigator.serial.requestPort()
    transport=new Transport(port)
    loader=new ESPLoader({transport,baudrate:460800,terminal})
    status('Comprobando la placa y leyendo la memoria…')
    await loader.main()
    dump=await backup(loader,progress)
    serial=await loader.chip.readMac(loader)
    check(serial,'Sin identificador de placa')
    step(2,'Copia de seguridad','Lectura completa. Guarda los 32 MB en una carpeta privada.')
})
bind('save',async()=>{
    const handle=await showSaveFilePicker({suggestedName:'Codol-copia-'+Date.now()+'.bin'})
    status('Guardando y comparando la copia…')
    const stream=await handle.createWritable()
    await stream.write(dump)
    await stream.close()
    const saved=await handle.getFile()
    check(saved.size===dump.length && await hash(await saved.arrayBuffer())===await hash(dump),'Copia no válida')
    existing=new TextDecoder().decode(dump.subarray(0x10050,0x10059))==='codol_175'
    if(existing) {
        await ownerData(dump.subarray(OWNER,OWNER+65))
        $('key').hidden=true
        $('ownerHelp').textContent='Se conservará la clave pública de la placa. Sin vinculación nueva también se mantendrán el Wi-Fi y el acceso actuales.'
    } else {
        $('effect').textContent='Sin vinculación se iniciará en modo eco local. El firmware actual se sustituirá.'
    }
    dump=null
    step(3,'Instalación','Copia verificada. Revisa las opciones de la placa.')
})
bind('install',async()=>{
    requireInput($('agree').checked,'Confirma que quieres instalar el firmware.')
    check(serial===await loader.chip.readMac(loader),'Ha cambiado la placa')
    let owner=null, settings=existing?null:new Uint8Array(4096).fill(255)
    if(!existing) {
        const f=$('public').files[0]
        requireInput(f?.size===65,'Elige el archivo público propietario.x963 de 65 bytes.')
        try { owner=await ownerData(new Uint8Array(await f.arrayBuffer())) }
        catch {requireInput(false,'El archivo no contiene la clave pública esperada.')}
    }
    if($('pair').checked) {
        const ssid=$('ssid').value,password=$('password').value,url=new URL('voice',base).href
        let invite
        try {
            config(ssid,password,url,'x'.repeat(43))
            invite=new URL($('code').value.trim())
        } catch {requireInput(false,'Revisa el Wi-Fi y la invitación. El servidor debe usar HTTPS.')}
        const code=invite.searchParams.get('code')
        requireInput(invite.protocol==='codol:' && invite.host==='pair' &&
            invite.searchParams.get('server')===base.href.slice(0,-1) &&
            /^[a-f0-9]{32}$/.test(code),'La invitación debe ser de este servidor.')
        const result=await get(new URL('v3/pair',base),{method:'POST',
            headers:{'Content-Type':'application/json'},body:JSON.stringify({name:'Còdol 1.75C',code})})
        settings=config(ssid,password,url,(await result.json()).token)
        $('password').value=$('code').value=''
    }
    started=true
    status('Escribiendo y verificando. Mantén el cable conectado…')
    await flash(loader,images,owner,settings,progress)
    started=false
    await disconnect()
    $('write').hidden=true
    $('stage').textContent='Instalación verificada'
    progress(1)
    status('Còdol se reinicia. Si lo has vinculado, activa el asistente desde Mi Còdol y confirma el perfil con BOOT.')
})
window.addEventListener('beforeunload',event=>{
    if(started) { event.preventDefault(); event.returnValue=true }
})
async function init() {
    if(!isSecureContext || !navigator.serial || !window.showSaveFilePicker)
        return status('Abre esta página con Chrome o Edge de escritorio en HTTPS o localhost.')
    const manifest=await (await get('build/manifest.json')).json()
    images=await kit(manifest,async name=>new Uint8Array(await (await get('build/'+name)).arrayBuffer()))
    $('version').textContent='0.3 · '+manifest.version
    $('start').disabled=false
    status('Kit comprobado. Elige la placa para empezar la copia.')
}
init().catch(()=>status('No se pudo comprobar el kit para la 1.75C. No se ha escrito nada.'))
