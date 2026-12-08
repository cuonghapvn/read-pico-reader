/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * Vietnamese port of flash/metalio-transport.js: logic unchanged, user-visible messages translated.
 * Đọc serial liên tục và giải mã SLIP tuyến tính riêng cho S31, tách biệt với giao thức chip/SDK khác.
 */
import {Transport} from './vendor/metalio/esptool-js-0.7.0.js';

export class S31Transport extends Transport{
  async readLoop(){
    if(this.s31LoopRunning)throw Error('Tác vụ nhận serial bị khởi động lặp.');
    this.s31LoopRunning=true;this.s31InputError=null;
    let reader;
    try{
      reader=this.reader=this.device.readable.getReader();
      while(true){
        const {value,done}=await reader.read();
        if(done)throw Error('Việc nhận serial đã kết thúc.');
        if(value?.length){
          if(this.buffer.length+value.length>0x100000)throw Error('Bộ đệm nhận serial vượt mức an toàn.');
          this.buffer=this.appendArray(this.buffer,value);
          this.s31Wake?.();
        }
      }
    }catch(error){
      // Sau khi tràn bộ đệm hoặc lỗi serial, không được ghép tiếp nửa gói cũ; phải kết thúc phiên.
      this.s31InputError=error;this.s31Wake?.();
    }finally{
      reader?.releaseLock();if(this.reader===reader)this.reader=undefined;this.s31LoopRunning=false;
    }
  }
  async read(timeout){
    if(this.s31Reading)throw Error('Hai thao tác đọc serial chồng nhau.');
    this.s31Reading=true;
    let started=false,escaping=false,length=0,scratch=new Uint8Array(1024);
    const append=byte=>{
      if(length===scratch.length){
        if(length>=65536)throw Error('Gói SLIP vượt độ dài an toàn.');
        const larger=new Uint8Array(scratch.length*2);larger.set(scratch);scratch=larger;
      }
      scratch[length++]=byte;
    };
    try{
      while(true){
        if(this.s31InputError)throw Error(`Lỗi đầu vào serial: ${this.s31InputError.name}: ${this.s31InputError.message}`);
        if(!this.buffer.length){
          let timer;
          try{
            await new Promise((resolve,reject)=>{
              this.s31Wake=resolve;
              timer=setTimeout(()=>reject(Error(`Nhận serial quá thời gian (gói này đã giải mã ${length} byte, escape ${escaping?'chưa xong':'bình thường'}).`)),timeout);
            });
          }finally{clearTimeout(timer);this.s31Wake=null;}
          continue;
        }
        const bytes=this.buffer;this.buffer=new Uint8Array(0);
        for(let i=0;i<bytes.length;i++){
          const byte=bytes[i];
          if(!started){
            if(byte!==0xc0)throw Error(`Đầu gói SLIP bất thường: 0x${byte.toString(16)}.`);
            started=true;
          }else if(escaping){
            escaping=false;
            if(byte===0xdc)append(0xc0);else if(byte===0xdd)append(0xdb);else throw Error('Chuỗi escape SLIP bất thường.');
          }else if(byte===0xdb)escaping=true;
          else if(byte===0xc0){
            if(!length)continue;
            // Byte dính liền sau dấu kết gói được giữ cho lần đọc kế, không diễn giải lại gói hiện tại.
            if(i+1<bytes.length)this.buffer=this.appendArray(bytes.subarray(i+1),this.buffer);
            return scratch.slice(0,length);
          }else append(byte);
        }
      }
    }finally{this.s31Reading=false;}
  }
  async write(data){
    if(!this.device.writable)throw Error('Đường gửi serial đã ngắt.');
    const writer=this.device.writable.getWriter();
    try{await writer.write(this.slipWriter(data));}finally{writer.releaseLock();}
  }
}
