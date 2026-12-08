/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * Vietnamese port of flash/metalio-native-stub.js: logic unchanged, user-visible messages translated.
 * Nạp RAM stub S31 của Espressif giống hệt esptool 5.5.0 gốc; kiểm tra SHA-256 cố định trước khi ghi vào RAM.
 */
import {require} from './metalio-flash-core.js';
export const S31_STUB_SHA256='bccb338d09714d35283048936056adc2ba4d2172a694ad1f79a08ed04cc242ad';
export async function loadS31Stub(fetcher=fetch){
  const response=await fetcher(new URL('./vendor/metalio/esp32s31-esptool-5.5.0.json',import.meta.url),{cache:'no-store',signal:AbortSignal.timeout(10000)});
  require(response.ok,'Không tải được RAM stub chính thức của S31. Chưa ghi gì vào máy.');
  const bytes=new Uint8Array(await response.arrayBuffer());
  const digest=Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',bytes)),b=>b.toString(16).padStart(2,'0')).join('');
  require(digest===S31_STUB_SHA256,'RAM stub S31 không qua kiểm tra SHA-256. Chưa ghi gì vào máy.');
  const json=JSON.parse(new TextDecoder().decode(bytes));
  require(json.text_start===788533248&&json.data_start===788647352&&json.entry===788538252,'Địa chỉ RAM stub S31 không khớp.');
  const decode=text=>Uint8Array.from(atob(text),c=>c.charCodeAt(0));
  return {...json,decodedText:decode(json.text),decodedData:decode(json.data),verified:true};
}
export async function runS31Stub(loader,stub){
  require(loader.chip?.CHIP_NAME==='ESP32-S31'&&loader.chip.IMAGE_CHIP_ID===32&&!loader.secureDownloadMode,'Cần cổng tải S31 chưa bật mã hoá.');
  require(!loader.syncStubDetected,'Chương trình tải đang chạy chưa rõ phiên bản. Hãy vào lại BOOT rồi kết nối.');
  require(stub?.verified,'RAM stub S31 chưa được xác minh.');
  loader.info('Đang nạp RAM stub S31 của Espressif (giống esptool 5.5.0 gốc)…');
  const block=loader.ESP_RAM_BLOCK;
  for(const [address,bytes]of [[stub.text_start,stub.decodedText],[stub.data_start,stub.decodedData]]){
    if(!bytes.length)continue;
    await loader.memBegin(bytes.length,Math.ceil(bytes.length/block),block,address);
    for(let at=0,sequence=0;at<bytes.length;at+=block,sequence++)await loader.memBlock(bytes.subarray(at,at+block),sequence);
  }
  await loader.memFinish(stub.entry);
  const hello=await loader.transport.read(5000);
  require(hello.length===4&&hello.every((v,i)=>v===[79,72,65,73][i]),'RAM stub S31 khởi động nhưng bắt tay thất bại.');
  loader.IS_STUB=true;await loader.applyUsbFlashWriteSize();
  loader.info('RAM stub S31 của Espressif đã chạy (cùng phiên bản esptool 5.5.0).');
  return loader.chip;
}
