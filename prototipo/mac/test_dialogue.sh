#!/bin/bash
# Exercise the packaged bridge with a fake provider. Run after Abrir.command --build.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/codol-bridge.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/voice"
cp build/1.7.1/Codol.app/Contents/Resources/voice/{empremta.py,server.py,voices.json,assistant03.py,home03.py,state03.py,fleet03.py} "$tmp/voice"
cp build/1.7.1/Codol.app/Contents/Resources/voice/session.py "$tmp/voice/original.py"
cat > "$tmp/voice/session.py" <<'PY'
import os,sys,base64,json
sys.path.insert(0,os.path.dirname(__file__))
import original as s
def blocked(*args,**kwargs): raise RuntimeError("No network")
s.relay.http.client.HTTPSConnection=blocked
import socket
socket.getaddrinfo=blocked
socket.socket=blocked
def fake(config,payload,deadline):
    assert "tools" not in payload
    assert payload["audio"]["voice"]=="coral"
    assert ("detalle concreto de prueba" in json.dumps(payload)) == (len(payload["messages"]) > 1 and not isinstance(payload["messages"][-1]["content"],str))
    assert not config.empremta_token
    n=len(payload["messages"])
    if isinstance(payload["messages"][-1]["content"],str):
        assert payload["messages"][-1]["content"]==s.relay.GREETING
        n=1
    else:
        assert n in (2,4,6,8)
        assert s.relay.CATALOG["character"] in payload["messages"][0]["content"]
        if n>2: assert payload["messages"][-2]["content"] == "¡Enhorabuena! " + str(n-2)
    pcm=bytes([n,3])*300000
    audio=base64.b64encode(s.relay.wav_input(pcm)).decode()
    return {"choices":[{"finish_reason":"stop","message":{"audio":{"transcript":"¡Enhorabuena! " + str(n),"data":audio}}}]}
s.relay.provider_json=fake
sys.exit(s.gui_session())
PY
cat > "$tmp/main.swift" <<'SWIFT'
import Foundation
let session = VoiceSession()
try session.start(provider:"openai",key:"mock-provider-key",personal:"",voiceID:"coral",personality:"Usa un detalle concreto de prueba.")
let silent = Data(repeating:0,count:256000)
var turn = Conversation()
func test(_ expected:UInt8, greeting:Bool = false) {
    var received: VoiceSession.Reply?
    let id = greeting ? nil : turn.submit()
    precondition(greeting || id != nil)
    session.send(greeting ? Data() : silent,summary:false,dialogue:id,greeting:greeting) { received = $0 }
    let deadline = Date().addingTimeInterval(6)
    while received == nil && Date() < deadline {
        RunLoop.main.run(until:Date().addingTimeInterval(0.01))
    }
    guard let r = received, r.status == 200, r.audio?.count == 600000, r.audio?.first == expected,
          r.gesture == (greeting ? nil : "celebrate"), turn.reply() else {
        print("failed response",expected,received?.status as Any)
        exit(1)
    }
    turn.played(at:20)
    precondition(turn.resume(at:21))
}
turn.begin()
test(1,greeting:true)
turn.wake(at:22)
test(2)
test(4)
test(6)
test(8)
precondition(turn.expire(at:40,speaking:false))
session.resetDialogue()
turn.wake(at:55)
test(2)
session.stop()
print("Swift → Python → WAV simulado → Swift OK · saludo sin gesto, 4 turnos con gesto, silencio, nueva conversación y audio de 600 kB. Sin red, micro ni altavoz.")
SWIFT
xcrun swiftc -target "$(uname -m)-apple-macosx13.0" -swift-version 5 -O -module-cache-path "$PWD/build/1.7.1/Modules" VoiceSession.swift OnDeviceVoice.swift PelusaCharacter.swift Conversation.swift "$tmp/main.swift" -o "$tmp/bridge"
"$tmp/bridge"
