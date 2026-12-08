// Page script: reads firmware/manifest.json, fills the flasher card, checks the browser, then wires the installer.
const $=s=>document.querySelector(s);
const flasher=$('#flasher'),badge=$('[data-badge]'),connect=$('[data-connect]'),browserEl=$('[data-browser]');
const fmtBytes=n=>n>=1048576?`${(n/1048576).toFixed(2)} MB`:`${(n/1024).toFixed(1)} KB`;
const hex=n=>'0x'+n.toString(16);

function setState(state,text){flasher.dataset.state=state;badge.textContent=text;}

function browserProblem(){
  const ua=navigator.userAgent;
  if(/Android|iPhone|iPad|Mobile/i.test(ua))return 'Điện thoại và máy tính bảng không hỗ trợ Web Serial. Hãy mở trang này bằng Chrome hoặc Edge trên máy tính.';
  if(!window.isSecureContext)return 'Trang cần mở qua HTTPS (hoặc http://localhost) thì trình duyệt mới cho dùng cổng serial.';
  if(!('serial' in navigator))return 'Trình duyệt này không có Web Serial. Hãy dùng Chrome hoặc Edge bản máy tính (Firefox và Safari không hỗ trợ).';
  if(!crypto?.subtle)return 'Trình duyệt thiếu Web Crypto, không kiểm được SHA-256.';
  return '';
}

async function main(){
  const manifestURL=new URL('./firmware/manifest.json',location.href).href;
  let manifest;
  try{
    const res=await fetch(manifestURL,{cache:'no-store'});
    if(!res.ok)throw Error(`HTTP ${res.status}`);
    manifest=await res.json();
    window.KiikoreadFlasher.validate(manifest,'metalio');
  }catch(e){
    setState('error','Lỗi gói nạp');
    browserEl.className='browser-check bad';browserEl.textContent=`Không đọc được hoặc không hợp lệ: firmware/manifest.json (${e.message}). Nút nạp bị khoá.`;
    return;
  }
  const parts=manifest.builds[0].parts;
  const app=parts.find(p=>p.path==='firmware.bin');
  $('[data-version]').textContent=manifest.version;
  $('[data-size]').textContent=`${fmtBytes(app.size)} (${app.size.toLocaleString('vi-VN')} byte)`;
  const built=$('[data-built]');
  if(manifest.built_at){
    const d=new Date(manifest.built_at);built.dateTime=manifest.built_at;
    built.textContent=d.toLocaleString('vi-VN',{year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',timeZoneName:'short'});
  }else built.textContent='không rõ';
  const layout=$('[data-layout]');
  for(const [name,[,,addr,size]] of Object.entries(manifest.layout||{})){
    const tr=document.createElement('tr');
    [name,hex(addr),fmtBytes(size)].forEach(t=>{const td=document.createElement('td');td.textContent=t;tr.append(td);});
    layout.append(tr);
  }
  const hashes=$('[data-hashes]');
  for(const p of parts){
    const li=document.createElement('li'),b=document.createElement('b'),c=document.createElement('code');
    b.textContent=`${p.path} · ${hex(p.offset)} · ${p.size.toLocaleString('vi-VN')} byte`;c.textContent=p.sha256;li.append(b,c);hashes.append(li);
  }
  const news=$('[data-news]');news.textContent='';
  $('[data-news-version]').textContent=`· ${manifest.version}`;
  for(const t of manifest.release_notes||[]){const li=document.createElement('li');li.textContent=t;news.append(li);}
  const tf=$('[data-tf-link]');tf.hidden=false;

  const problem=browserProblem();
  if(problem){
    setState('unsupported','Trình duyệt chưa phù hợp');
    browserEl.className='browser-check bad';browserEl.textContent=problem;
    return;
  }
  browserEl.className='browser-check ok';browserEl.textContent='Trình duyệt hỗ trợ Web Serial. Sẵn sàng khi bạn đã đưa máy vào chế độ BOOT.';
  try{
    const {initInstaller}=await import('./installer.js');
    initInstaller({manifest,manifestURL,root:flasher});
    connect.disabled=false;setState('ready','Sẵn sàng');
  }catch(e){
    setState('error','Lỗi trình nạp');browserEl.className='browser-check bad';browserEl.textContent=`Không nạp được mô-đun trình nạp: ${e.message}`;
  }
}
main().catch(e=>{setState('error','Lỗi trang');browserEl.className='browser-check bad';browserEl.textContent=`Lỗi không mong đợi: ${e.message}`;});
