/* SPDX-License-Identifier: Apache-2.0
 * Vietnamese port of flash/flasher-integrity.js: logic unchanged (profiles, offsets, size caps, SHA-256, chip/project identity),
 * only the 'metalio' profile is kept and user-visible messages are translated.
 * Kiểm tra bản chụp gói nạp theo thiết bị: chống cache cũ, đổi phiên bản giữa chừng và ghi nhầm máy.
 */
(() => {
  const profiles={
    metalio:{family:'ESP32-S31',chip:32,project:'Kiikoread_Metalio_S31',prefix:'Metalio-S31-update',offsets:[0x2000,0x8000,0x10000,0xd000],max:0x500000}
  };
  const filenames=['bootloader.bin','partitions.bin','firmware.bin','ota_data_initial.bin'];
  const digest=async bytes=>[...new Uint8Array(await crypto.subtle.digest('SHA-256',bytes))].map(v=>v.toString(16).padStart(2,'0')).join('');
  function validate(manifest,device='metalio'){
    const model=profiles[device];
    if(!model||!/^\d+\.\d+\.\d+(?:-rc\d+)?$/.test(manifest.version)||manifest.new_install_prompt_erase!==true||manifest.builds?.length!==1||manifest.builds[0].chipFamily!==model.family||manifest.builds[0].parts?.length!==4)throw Error('Danh mục gói nạp không khớp với thiết bị đã chọn. Đã dừng cài đặt.');
    const seen=new Set();
    for(const part of manifest.builds[0].parts){const index=model.offsets.indexOf(part.offset);if(index<0||seen.has(index))throw Error('Địa chỉ nạp không thuộc thiết bị đã chọn.');seen.add(index);}
    if(device==='metalio'&&(manifest.board!=='metalio47'||manifest.project!==model.project||manifest.pico_ota?.layout!=='metalio-s31-dual-5m-v1'))throw Error('Phân vùng hoặc định danh dự án Metalio không khớp.');
    return model;
  }
  function appVersion(bytes,model){
    const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
    if(bytes.length<288||bytes[0]!==0xe9||view.getUint16(12,true)!==model.chip||view.getUint32(32,true)!==0xabcd5432)throw Error('Định danh chip của tệp tải về không khớp.');
    const field=offset=>{const raw=bytes.slice(offset,offset+32);if(!raw.includes(0))throw Error('Nhãn firmware bị hỏng.');return new TextDecoder().decode(raw).split('\0')[0];};
    if(field(80)!==model.project)throw Error('Dự án của firmware khác với thiết bị đã chọn. Đã dừng cài đặt.');return field(48);
  }
  // archiveFiles: pass {} when every part already carries sha256/size (our manifest does); then each part.path is used as-is
  // relative to the manifest URL (no upstream "../Metalio-S31-update-<ver>.bin" special case).
  async function prepare(manifest,manifestURL,archiveFiles,device='metalio'){
    const model=validate(manifest,device), snapshot=JSON.parse(JSON.stringify(manifest));
    const urls=[],verified=[];let disposed=false;
    const dispose=()=>{if(disposed)return;disposed=true;urls.forEach(url=>URL.revokeObjectURL(url));};
    try{
      const requests=snapshot.builds[0].parts.map(part=>{
        const index=model.offsets.indexOf(part.offset),name=filenames[index],info=part.sha256?part:archiveFiles?.[name];
        const max=[0x6000,0x1000,model.max,0x2000][index];
        if(!info||!/^[a-f0-9]{64}$/.test(info.sha256)||!Number.isSafeInteger(info.size)||info.size<=0||info.size>max)throw Error('Gói nạp thiếu thông tin toàn vẹn hợp lệ.');
        const target=name==='firmware.bin'&&!archiveFiles?`../${model.prefix}-${manifest.version}.bin`:part.path;
        const url=new URL(target,manifestURL);
        if(url.origin!==new URL(manifestURL).origin||!['https:','http:'].includes(url.protocol))throw Error('Nguồn tệp nạp không trùng với danh mục đã chọn.');
        url.searchParams.set('sha256',info.sha256);return {part,name,info,url:url.href};
      });
      const results=await Promise.allSettled(requests.map(async({part,name,info,url})=>{
        const response=await fetch(url,{cache:'no-store'});if(!response.ok)throw Error(`Tải tệp thất bại (${response.status}). Chưa ghi gì vào máy.`);
        const data=new Uint8Array(await response.arrayBuffer());
        if(data.length!==info.size||await digest(data)!==info.sha256)throw Error(`${name} không qua kiểm tra SHA-256. Đã dừng cài đặt.`);
        if(name==='firmware.bin'&&appVersion(data,model)!==manifest.version)throw Error('Phiên bản nội bộ của firmware không khớp với phiên bản đã chọn.');
        if(name==='bootloader.bin'&&(data[0]!==0xe9||new DataView(data.buffer).getUint16(12,true)!==model.chip))throw Error('Chip của bootloader không khớp.');
        verified.push({name,offset:part.offset,data,sha256:info.sha256});
        part.path=URL.createObjectURL(new Blob([data],{type:'application/octet-stream'}));urls.push(part.path);
      }));
      const failure=results.find(r=>r.status==='rejected');if(failure)throw failure.reason;
      const url=URL.createObjectURL(new Blob([JSON.stringify(snapshot)],{type:'application/json'}));urls.push(url);
      return {url,dispose,parts:verified,manifest:snapshot};
    }catch(error){dispose();throw error;}
  }
  window.KiikoreadFlasher=Object.freeze({prepare,validate,digest});
})();
