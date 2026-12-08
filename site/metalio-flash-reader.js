/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * Vietnamese port of flash/metalio-flash-reader.js: logic unchanged, user-visible messages translated.
 * Giới hạn số gói READ_FLASH đang bay theo giao thức Espressif, xác nhận từng gói và kiểm khung MD5 cuối; không sửa Flash.
 */
import {require} from './metalio-flash-core.js';
import SparkMD5 from './vendor/metalio/spark-md5-3.0.2.js';
const failed=new WeakSet();
const word=value=>{const data=new Uint8Array(4);new DataView(data.buffer).setUint32(0,value,true);return data;};
const hex=data=>Array.from(data,b=>b.toString(16).padStart(2,'0')).join('');

export function flashDataMD5(data){return SparkMD5.ArrayBuffer.hash(data.buffer.slice(data.byteOffset,data.byteOffset+data.byteLength));}
export async function verifyS31Flash(loader,address,data){
  require(loader.chip?.IMAGE_CHIP_ID===32&&loader.IS_STUB,'Cần chương trình tải S31 đã nhận diện.');
  require(!failed.has(loader),'Phiên đọc đã bị ngắt. Hãy kết nối lại.');
  require(data instanceof Uint8Array&&data.length>0&&Number.isSafeInteger(address)&&address>=0&&address+data.length<=0x1000000,'Vùng kiểm tra Flash không hợp lệ.');
  const actual=await loader.flashMd5sum(address,data.length);
  require(typeof actual==='string'&&/^[0-9a-f]{32}$/i.test(actual)&&actual.toLowerCase()===flashDataMD5(data),'MD5 tính trên máy không khớp. Không thể xác nhận đã ghi thành công.');
  return actual.toLowerCase();
}

export async function readS31Flash(loader,address,size,onProgress=()=>{},timeoutMs=Math.max(15000,Math.ceil(size/65536)*1000)){
  require(loader.chip?.IMAGE_CHIP_ID===32&&loader.IS_STUB,'Cần chương trình tải S31 đã nhận diện.');
  require(!failed.has(loader),'Phiên đọc đã bị ngắt. Hãy đóng trang và kết nối lại.');
  require(Number.isSafeInteger(address)&&Number.isSafeInteger(size)&&address>=0&&size>0&&address+size<=0x1000000,'Vùng đọc vượt quá Flash S31.');
  const data=new Uint8Array(size),hash=new SparkMD5.ArrayBuffer();
  // Chia khối WebSerial khác serial của máy chủ; chỉ cho một gói nhỏ đang bay tới khi được xác nhận.
  const packetSize=512,windowSize=1;
  const request=new Uint8Array(16),view=new DataView(request.buffer);
  [address,size,packetSize,windowSize].forEach((value,index)=>view.setUint32(index*4,value,true));
  let timer,received=0,phase='chờ xác nhận lệnh đọc',stopped=false;
  const running=()=>require(!stopped,'Đã huỷ việc đọc.');
  async function packet(){
    // SLIP có thể chứa khung rỗng phân tách; bỏ qua có giới hạn, không coi là dữ liệu hay giá trị kiểm.
    for(let empty=0;empty<8;empty++){
      running();const next=await loader.transport.read(5000);running();
      if(next instanceof Uint8Array&&next.length===0)continue;
      return next;
    }
    throw Error('Nhận quá nhiều khung dữ liệu rỗng.');
  }
  try{
    await Promise.race([
      (async()=>{
        require(await loader.checkCommand('read flash',loader.ESP_READ_FLASH,request,undefined,undefined,5000)===0,'S31 từ chối đọc Flash.');
        running();
        while(received<size){
          phase='chờ gói dữ liệu';const bytes=await packet();
          require(bytes instanceof Uint8Array&&bytes.length===Math.min(packetSize,size-received),'Độ dài gói dữ liệu Flash bất thường. Hãy kết nối lại.');
          data.set(bytes,received);hash.append(bytes.slice().buffer);received+=bytes.length;
          phase='gửi xác nhận đã nhận';running();await loader.transport.write(word(received));running();onProgress(received,size);
        }
        // Phải nhận khung kết thúc trước khi cho lệnh kế tiếp dùng cùng cổng.
        phase='chờ gói MD5 kết thúc';const digest=await packet();
        require(digest instanceof Uint8Array&&digest.length===16,'Việc đọc Flash thiếu gói kiểm tra cuối.');
        require(hash.end()===hex(digest),'MD5 của dữ liệu đọc lại không khớp. Đã dừng.');
      })(),
      new Promise((_,reject)=>{timer=setTimeout(()=>{stopped=true;reject(Error('Đọc Flash quá thời gian.'));},timeoutMs);})
    ]);
    return data;
  }catch(error){
    stopped=true;failed.add(loader);
    const buffered=typeof loader.transport.inWaiting==='function'?loader.transport.inWaiting():'không rõ';
    throw Error(`Đọc Flash bị gián đoạn: ${received}/${size} byte, đang ${phase}, bộ đệm nhận ${buffered} byte. ${error.message} Đã dừng. Hãy vào lại BOOT rồi kết nối.`,{cause:error});
  }finally{clearTimeout(timer);hash.destroy();}
}
