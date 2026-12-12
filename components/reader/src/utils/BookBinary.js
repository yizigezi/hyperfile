import { fs } from './FileSystem/FileSystem.js'
function decodeUtf8(value) {
 if(typeof value==='string')return value
 if(value==null)return ''
 if(value instanceof ArrayBuffer)value=new Uint8Array(value)
 if(ArrayBuffer.isView(value)){
  const b=new Uint8Array(value.buffer,value.byteOffset,value.byteLength);let out=''
  for(let i=0;i<b.length;){const a=b[i++];if(a<128)out+=String.fromCharCode(a);else if((a&224)===192&&i<b.length)out+=String.fromCharCode(((a&31)<<6)|(b[i++]&63));else if((a&240)===224&&i+1<b.length)out+=String.fromCharCode(((a&15)<<12)|((b[i++]&63)<<6)|(b[i++]&63));else if((a&248)===240&&i+2<b.length){let cp=((a&7)<<18)|((b[i++]&63)<<12)|((b[i++]&63)<<6)|(b[i++]&63);cp-=65536;out+=String.fromCharCode(55296+(cp>>10),56320+(cp&1023))}else out+='\ufffd'}return out
 }
 return String(value)
}
export async function readBinary(path){
 const mod=await import('reader_native').then(m=>m.default||m)
 if(!mod||typeof mod.readBinary!=='function')throw new Error('阅读器原生模块未加载')
 return mod.readBinary(path)
}
export async function readBookSource(path){
 const ext=String(path||'').split('.').pop().toLowerCase()
 if(ext==='epub'||ext==='umd')return readBinary(path)
 return decodeUtf8(await fs.readFile(path))
}
