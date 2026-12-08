/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * Vietnamese port of flash/metalio-connection.js: logic unchanged, user-visible messages translated.
 * Dùng reset tải qua Espressif USB JTAG, giới hạn thời gian bắt tay chỉ-đọc; không ghi Flash.
 */
import {require} from './metalio-flash-core.js';
import {loadS31Stub,runS31Stub} from './metalio-native-stub.js';

export async function prepareS31Flash(loader,size){
  require(loader.chip?.IMAGE_CHIP_ID===32&&loader.IS_STUB,'Cần chương trình tải chính thức của S31.');
  require(size===0x1000000,'Cần Flash S31 16 MB đã được xác nhận.');
  // Giống esptool gốc flash_set_parameters: chỉ đặt hình học flashchip trong RAM, không xoá/ghi Flash.
  const request=new Uint8Array(24),view=new DataView(request.buffer);
  [0,size,0x10000,0x1000,0x100,0xffff].forEach((value,index)=>view.setUint32(index*4,value,true));
  require(await loader.checkCommand('set SPI params',0x0b,request,undefined,undefined,5000)===0,'Không khởi tạo được thông số Flash S31. Chưa ghi gì vào máy.');
}

export async function prepareS31Download(loader){
  require(loader.chip?.CHIP_NAME==='ESP32-S31'&&loader.chip.IMAGE_CHIP_ID===32,'Đây không phải cổng tải của S31. Chưa ghi gì vào máy.');
  if(loader.secureDownloadMode||loader.syncStubDetected)return;
  require(loader.transport.getVid()===0x303a&&loader.transport.getPid()===0x1001,'Cần cổng tải USB JTAG của S31.');
  // Thanh ghi và thứ tự lấy theo esptool 5.5.0 của Espressif; watchdog lúc chạy vẫn do mã khởi động firmware cấu hình.
  await loader.writeReg(0x20801018,0x50d83aa1);
  await loader.writeReg(0x20801000,0);
  await loader.writeReg(0x20801018,0);
  await loader.writeReg(0x20801020,0x50d83aa1);
  const swd=await loader.readReg(0x2080101c);
  await loader.writeReg(0x2080101c,(swd|0x40000)>>>0);
  await loader.writeReg(0x20801020,0);
}

export async function connectS31(loader, timeoutMs=30000, nativeStub=null){
  const stub=nativeStub||await loadS31Stub();
  let timer;const runStub=loader.runStub;
  loader.runStub=async function(){await prepareS31Download(this);return runS31Stub(this,stub);};
  try{
    await Promise.race([
      loader.main('usb_reset'),
      new Promise((_,reject)=>{timer=setTimeout(()=>reject(Error('Bắt tay với S31 quá thời gian, chưa ghi gì vào máy. Hãy đóng các tab nạp khác, vào lại chế độ BOOT rồi kết nối.')),timeoutMs);})
    ]);
    require(loader.chip?.CHIP_NAME==='ESP32-S31'&&loader.chip.IMAGE_CHIP_ID===32&&loader.IS_STUB,'Chưa kết nối được tới cổng tải S31 được hỗ trợ. Chưa ghi gì vào máy.');
  }finally{clearTimeout(timer);loader.runStub=runStub;}
}

export function connectionMessage(error){
  if(error.name==='NotFoundError')return 'Bạn đã huỷ chọn cổng. Chưa ghi gì vào máy.';
  if(error.name==='NetworkError'||error.name==='InvalidStateError')return 'Không mở được cổng serial hoặc cổng đã ngắt. Chưa ghi gì vào máy. Hãy đóng các tab nạp khác và Serial Monitor, vào lại BOOT rồi kết nối.';
  if(/Failed to connect with the device/.test(error.message))return 'Bắt tay tải với S31 thất bại. Chưa ghi gì vào máy. Hãy vào lại chế độ BOOT rồi kết nối.';
  return error.message;
}
