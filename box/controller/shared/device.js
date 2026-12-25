import './creator.js';
import './identity.js';
import {openDemo} from './demo.js';
// Host-independent raw MIDI. Native host owns BT/USB framing. Browsers use Web MIDI.
export async function openDevice(target,onMessage,onDisconnect,{inputId,outputId}={}) {
  if(new URLSearchParams(location.search).get('demo')==='1') return openDemo(onMessage);
  if(!navigator.requestMIDIAccess)throw Error('This browser does not provide MIDI access. Open the controller in the companion app or a browser with Web MIDI.');
  const access=await navigator.requestMIDIAccess({sysex:true});
  const outputs=[...access.outputs.values()].filter(p=>p.state!=='disconnected' && (outputId?p.id===outputId:/resona\s*box/i.test(p.name)));
  const inputs=[...access.inputs.values()].filter(p=>p.state!=='disconnected' && (inputId?p.id===inputId:/resona\s*box/i.test(p.name)));
  if(!outputs.length||!inputs.length)throw Error('No Resona Box MIDI device found. Check the connection and MIDI permission.');
  if(outputs.length!==1||inputs.length!==1)throw Error('More than one matching MIDI device is available. Choose ports in the controller or disconnect other MIDI devices.');
  const output=outputs[0],input=inputs[0];
  const client=new ResonaBridge.Client(bytes=>output.send(bytes));
  input.onmidimessage=event=>{client.handleMessage(event.data);onMessage(event.data);};
  try {
    const identity=await client.identify();
    // Any version of the App: the editor protocol carries its own version (see protocol.js).
    if(identity.mode!=='app'||identity.appId!==target.appId)throw Error(`Requires ${target.appName||target.appId}; the Box runs something else.`);
  }catch(e){input.onmidimessage=null;client.close();throw e;}
  client.close();
  access.onstatechange=event=>{if(event.port.state==='disconnected')onDisconnect();};
  return {transport:window.CreatorHost?'native':'web-midi',send:bytes=>output.send(bytes),close(){input.onmidimessage=null;access.onstatechange=null;}};
}
