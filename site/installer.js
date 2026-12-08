/* Vietnamese port of flash/metalio-installer.js. Flash logic and every safety check are unchanged
 * (same order: port filter VID 0x303a/PID 0x1001, chip/secure-boot/16 MB checks, partition table compare,
 * slot choice, write, device-side MD5, protected-area recheck, watchdog reset).
 * Differences: inline card instead of a <dialog>; "clear settings" checkbox became a two-option radio;
 * file paths come from the site's own firmware/ directory (prepare(..., {}, 'metalio')); step list added.
 * Kiểm tra trước rồi mới ghi; giữ nguyên các bước an toàn của bản gốc. */
import {require,equal,partitionTable,selectedSlot,installationParts} from './metalio-flash-core.js';
import {connectS31,prepareS31Flash,connectionMessage} from './metalio-connection.js';
import {readS31Flash,verifyS31Flash} from './metalio-flash-reader.js';

const STEPS=['connect','check','write','verify','reboot'];

export function initInstaller({manifest,manifestURL,root}){
  const q=s=>root.querySelector(s);
  const status=q('[data-status]'),log=q('[data-log]'),progress=q('progress'),connect=q('[data-connect]');
  const modes=[...root.querySelectorAll('input[name="mode"]')],copy=q('[data-copy-log]');
  const steps=Object.fromEntries(STEPS.map(s=>[s,q(`[data-step="${s}"]`)]));
  const isFull=()=>root.querySelector('input[name="mode"]:checked').value==='full';
  let loader,transport,bundle,plan,protectedBefore,checking=false,writing=false,complete=false;

  const say=text=>{status.textContent=text;};
  const append=text=>{log.textContent=(log.textContent+String(text)+'\n').slice(-18000);log.scrollTop=log.scrollHeight;};
  function mark(step,state){ // state: active | done | error | ''
    const el=steps[step];el.dataset.state=state;
    if(state==='active')el.setAttribute('aria-current','step');else el.removeAttribute('aria-current');
  }
  function resetSteps(){STEPS.forEach(s=>mark(s,''));}
  const beforeUnload=e=>{e.preventDefault();e.returnValue='';};
  copy.addEventListener('click',async()=>{
    try{await navigator.clipboard.writeText(log.textContent);copy.textContent='Đã chép';}
    catch{const r=document.createRange();r.selectNodeContents(log);const s=getSelection();s.removeAllRanges();s.addRange(r);copy.textContent='Đã chọn, nhấn Ctrl+C';}
    setTimeout(()=>{copy.textContent='Chép nhật ký';},2500);
  });

  async function read(address,size,label){
    const started=performance.now();let last=0;
    say(`${label} (0/${size} byte)…`);append(`${label}: 0x${address.toString(16)}, ${size} byte`);
    const bytes=await readS31Flash(loader,address,size,(done,total)=>{
      const now=performance.now();if(now-last<200&&done!==total)return;last=now;
      say(`${label}: ${Math.floor(done/total*100)}% (${done}/${total} byte)`);
      if(checking)progress.value=done/total*100;
    });
    append(`${label}: đọc và kiểm MD5 đạt, ${Math.round(performance.now()-started)} ms`);return bytes;
  }
  async function disconnect(){
    const previous=transport;transport=loader=null;if(!previous)return;
    let timer;
    try{
      // Nếu driver kẹt khi ghi, thông báo lỗi và nút vẫn phải dùng được; không dùng lại cổng chưa nhả.
      await Promise.race([previous.disconnect(),new Promise((_,reject)=>{timer=setTimeout(()=>reject(Error('Không nhả được cổng serial. Hãy đóng tab nạp này rồi thử lại.')),2000);})]);
    }catch(error){append(error.message);}finally{clearTimeout(timer);}
  }
  function lock(on){connect.disabled=on;modes.forEach(m=>{m.disabled=on;});}

  connect.addEventListener('click',async()=>{
    if(checking||writing||complete)return;
    checking=true;lock(true);plan=null;resetSteps();progress.value=0;
    try{
      mark('connect','active');
      // Chọn cổng ngay trong lần bấm này, trước mọi lệnh await tải xuống, để không mất thao tác của người dùng.
      const port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
      await disconnect();say('Đang tải và kiểm tra firmware đã chọn…');
      bundle?.dispose();bundle=await window.KiikoreadFlasher.prepare(manifest,manifestURL,{},'metalio');
      append('Đã tải 4 tệp từ trang này và kiểm SHA-256 + định danh chip/dự án.');
      const {ESPLoader}=await import('./vendor/metalio/esptool-js-0.7.0.js');
      const {S31Transport}=await import('./metalio-transport.js');
      transport=new S31Transport(port);loader=new ESPLoader({transport,baudrate:115200,romBaudrate:115200,serialOptions:{bufferSize:65536},terminal:{clean(){},write:append,writeLine:append}});
      say('Đang reset cổng tải USB JTAG và nhận diện S31 (tối đa 30 giây)…');
      append('Cách kết nối: reset tải Espressif USB JTAG (usb_reset). Chưa ghi Flash.');
      await connectS31(loader);
      mark('connect','done');mark('check','active');
      const security=await loader.getSecurityInfo();
      require(security.chipId===32&&!security.parsedFlags.SECURE_BOOT_EN&&!security.parsedFlags.SECURE_DOWNLOAD_ENABLE&&((security.flashCryptCnt.toString(2).match(/1/g)||[]).length%2===0),'Máy này đã bật Secure Boot hoặc mã hoá Flash, không dùng được gói cài này.');
      const capacity=await loader.detectFlashSize();require(loader.flashSizeBytes(capacity)>=0x1000000,'Dung lượng Flash dưới 16 MB.');
      await prepareS31Flash(loader,loader.flashSizeBytes(capacity));
      append('Khởi tạo Flash: đặt theo esptool cục bộ 16 MB / khối 64 KiB / sector 4 KiB / trang 256 byte. Chưa ghi.');
      const mac=await loader.chip.readMac(loader);append(`MAC của S31: ${mac} / ${capacity}`);
      append('Cách đọc: xác nhận từng gói 512 byte, một gói đang bay; mỗi lần đọc đủ đều kiểm MD5.');
      const table=bundle.parts.find(p=>p.name==='partitions.bin');partitionTable(table.data);
      say('Đang đối chiếu bảng phân vùng và vị trí khởi động…');
      protectedBefore=await read(0x8000,0x8000,'Đọc bảng phân vùng và bản ghi khởi động');
      const expected=new Uint8Array(4096).fill(255);expected.set(table.data);
      const compatible=equal(protectedBefore.slice(0,4096),expected);
      if(!compatible){
        require(isFull(),'Bảng phân vùng trong máy khác gói này (thường là máy còn firmware gốc). Hãy chọn "Cài mới toàn phần" rồi kết nối lại; sách trên thẻ TF vẫn được giữ.');
        plan={full:true,mac};say(`Đã nhận diện S31 ${mac}. Sẽ cài lại gói nền và xoá cài đặt trong máy.`);
      }else{
        const slot=selectedSlot(protectedBefore.slice(0x5000,0x7000));
        const app=bundle.parts.find(p=>p.name==='firmware.bin');require(Math.ceil(app.data.length/4096)*4096<=slot.size,'Firmware lớn hơn khe khởi động.');
        // Theo yêu cầu gốc: không kiểm tra thương hiệu firmware hiện tại, cập nhật thẳng vào khe khởi động đã xác nhận.
        plan={full:false,slot,mac};say(`Đã kết nối S31, đang nạp ${manifest.version}.`);
      }
      append(`Không sao lưu trước khi nạp; cài đặt trong máy: ${isFull()?'xoá':'giữ'}, tệp trên thẻ TF: giữ.`);
      mark('check','done');
      checking=false;await flashPlan();
    }catch(error){
      append(error.stack||error.message);say(connectionMessage(error));
      STEPS.forEach(s=>{if(steps[s].dataset.state==='active')mark(s,'error');});
      await disconnect();
    }
    finally{checking=false;lock(false);}
  });

  async function flashPlan(){
    if(!plan||!loader||writing||complete)return;
    writing=true;lock(true);let imageVerified=false;
    addEventListener('beforeunload',beforeUnload);
    try{
      require(!plan.full||isFull(),'Cài lần đầu cần chọn rõ "Cài mới toàn phần".');
      // Kiểm lại máy không đổi sau bước kiểm tra; phiên bản đã bấm được giữ nguyên suốt lúc ghi.
      require(await loader.chip.readMac(loader)===plan.mac,'Định danh thiết bị đã thay đổi.');
      require(equal(await read(0x8000,0x8000,'Kiểm lại bảng phân vùng và bản ghi khởi động'),protectedBefore),'Bản ghi khởi động đã đổi sau bước kiểm tra. Hãy kết nối lại.');
      const parts=installationParts(bundle,plan,manifest.requires_bootloader_update===true);
      parts.sort((a,b)=>a.address-b.address);
      mark('write','active');
      say('Đang ghi. Hãy giữ trang này mở và giữ nguyên cáp USB…');append(`Ghi ${manifest.version}: ${plan.full?'cài mới toàn phần':`0x${plan.slot.address.toString(16)}`}`);
      await loader.writeFlash({fileArray:parts,flashSize:'keep',flashMode:'keep',flashFreq:'keep',eraseAll:false,compress:true,reportProgress:(index,written,total)=>{progress.value=Math.floor((index+written/total)/parts.length*75);}});
      mark('write','done');mark('verify','active');
      for(let i=0;i<parts.length;i++){
        say(`Đang kiểm MD5 ngay trên máy ${i+1}/${parts.length}…`);
        const md5=await verifyS31Flash(loader,parts[i].address,parts[i].data);
        append(`MD5 trên máy đạt: 0x${parts[i].address.toString(16)}, ${parts[i].data.length} byte, ${md5}`);progress.value=75+Math.floor((i+1)/parts.length*20);
      }
      imageVerified=true;
      if(isFull()){
        say('Firmware đã được kiểm, đang xoá cài đặt trong máy…');
        await loader.writeFlash({fileArray:[{address:0x9000,data:new Uint8Array(0x4000).fill(255)}],flashSize:'keep',flashMode:'keep',flashFreq:'keep',eraseAll:false,compress:true});
      }
      const after=await read(0x8000,0x8000,'Đối chiếu vùng dữ liệu được bảo vệ');
      if(!plan.full){
        require(equal(after.slice(0,4096),protectedBefore.slice(0,4096))&&equal(after.slice(0x5000),protectedBefore.slice(0x5000)),'Vùng bảo vệ không qua kiểm tra. Hãy giữ lại nhật ký.');
        require(isFull()?after.slice(0x1000,0x5000).every(v=>v===255):equal(after.slice(0x1000,0x5000),protectedBefore.slice(0x1000,0x5000)),'Cài đặt trong máy không qua kiểm tra.');
      }else{
        const table=new Uint8Array(4096).fill(255);table.set(bundle.parts.find(p=>p.name==='partitions.bin').data);
        require(equal(after.slice(0,4096),table)&&equal(after.slice(0x5000,0x7000),bundle.parts.find(p=>p.name==='ota_data_initial.bin').data),'Phân vùng hoặc bản ghi khởi động của gói nền không qua kiểm tra.');
        require(equal(after.slice(0x7000),protectedBefore.slice(0x7000)),'Việc cài gói nền đã ảnh hưởng tới vùng được bảo vệ.');
        require(after.slice(0x1000,0x5000).every(v=>v===255),'Việc xoá cài đặt không qua kiểm tra.');
      }
      mark('verify','done');mark('reboot','active');
      complete=true;progress.value=100;say('Firmware và vùng dữ liệu đã được kiểm, đang khởi động lại…');
      // Reset theo trình tự watchdog_reset kế thừa từ Espressif S31; không ghi eFuse.
      try{await loader.writeReg(0x20801018,0x50d83aa1);await loader.writeReg(0x20801004,2000);await loader.writeReg(0x20801000,0xd0000102);await loader.writeReg(0x20801018,0);}catch(error){append(`Reset: ${error.message}`);}
      mark('reboot','done');
      say(`Cài đặt và kiểm tra trên máy đã xong. Hãy xem máy đã chạy ${manifest.version} chưa; nếu dừng ở BOOT, bấm nhanh nút reset.`);connect.hidden=true;
    }catch(error){
      append(error.stack||error.message);
      STEPS.forEach(s=>{if(steps[s].dataset.state==='active')mark(s,'error');});
      say(`${imageVerified?'Firmware đã được kiểm nhưng phần kết thúc chưa xong':'Thao tác chưa hoàn tất, không thể xác nhận đã ghi thành công'}: ${error.message}. Hãy giữ lại nhật ký.`);connect.hidden=false;plan=null;
    }
    finally{writing=false;lock(false);removeEventListener('beforeunload',beforeUnload);await disconnect();}
  }
}
