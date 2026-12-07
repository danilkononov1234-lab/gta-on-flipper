#![cfg_attr(target_os="none",no_std)]
#![cfg_attr(any(target_os="none",wp2_sim),no_main)]
#[cfg(not(any(target_os="none",wp2_sim)))]fn main(){}
#[cfg(any(target_os="none",wp2_sim))]mod engine;
#[cfg(any(target_os="none",wp2_sim))]mod device{
use cmf_wp2_app::{Api,BUTTON,CROWN,PAUSE,RESUME,TOUCH_DOWN,TOUCH_UP};
use crate::engine::{self,Game,V};
use core::fmt::Write;
cmf_wp2_app::entry!(main);
cmf_wp2_app::app_icon!();
const SIZE:usize=233;const BAND:usize=8;
const PAL:[u16;40]=[0x0000,0xffff,0x9edf,0x65bb,0x3c91,0x214d,0x1950,0x2965,0x630c,0x9cf3,0xc618,0x9bc0,0xe5c0,0x2920,0x2a9a,0x1bd5,0x03cd,0x04d9,0x05ff,0x7eff,0xfde0,0xfaa0,0x7548,0x3ca5,0xb69a,0xc984,0xfbb9,0x7a0f,0x4210,0x0ae5,0x4c9b,0x9dbd,0x21fd,0x43fe,0x65ff,0x86ff,0xa77f,0xded8,0x5249,0x736c];
static mut F:[u8;SIZE*SIZE]=[0;SIZE*SIZE];static mut OUT:[u16;466*BAND]=[0;466*BAND];static mut HASH:[u32;59]=[0;59];static mut VALID:bool=false;
fn invalidate(){unsafe{VALID=false;}}
fn rect(x:i32,y:i32,w:i32,h:i32,c:u8){let l=x.clamp(0,233);let r=(x+w).clamp(0,233);let t=y.clamp(0,233);let b=(y+h).clamp(0,233);if l>=r||t>=b{return}unsafe{let p=core::ptr::addr_of_mut!(F).cast::<u8>();for j in t..b{core::ptr::write_bytes(p.add(j as usize*SIZE+l as usize),c,(r-l)as usize);}}}
fn disc(x:i32,y:i32,r:i32,c:u8){for j in -r..=r{let mut d=r;while d*d+j*j>r*r{d-=1;}rect(x-d,y+j,d*2+1,1,c);}}
fn line(x:i32,y:i32,x2:i32,y2:i32,r:i32,c:u8){let dx=x2-x;let dy=y2-y;let n=dx.abs().max(dy.abs()).max(1);if n>500{return}for j in 0..=n{if j%2==0||j==n{disc(x+dx*j/n,y+dy*j/n,r,c);}}}
fn show(a:&Api){unsafe{let f=core::ptr::addr_of!(F).cast::<u8>();let o=core::ptr::addr_of_mut!(OUT).cast::<u16>();let hashes=core::ptr::addr_of_mut!(HASH).cast::<u32>();let mut y=0usize;while y<466{let n=BAND.min(466-y);let mut h=2166136261u32;for yy in y/2..(y+n+1)/2{for x in 0..SIZE{h=(h^(*f.add(yy*SIZE+x)as u32)).wrapping_mul(16777619);}}let hp=hashes.add(y/BAND);if !VALID||*hp!=h{for j in 0..n{let src=f.add((y+j)/2*SIZE);let dst=o.add(j*466);for x in 0..SIZE{let c=PAL[*src.add(x)as usize];*dst.add(x*2)=c;*dst.add(x*2+1)=c;}}let p=core::slice::from_raw_parts(o,n*466);if a.pixels(p,0,y as i16,466,n as u16)>=0{*hp=h;}else{*hp=!h;}}y+=n;}VALID=true;}a.show();}
fn glyph(c:u8)->[u8;7]{match c{b'A'=>[14,17,17,31,17,17,17],b'B'=>[30,17,17,30,17,17,30],b'C'=>[14,17,16,16,16,17,14],b'D'=>[30,17,17,17,17,17,30],b'E'=>[31,16,16,30,16,16,31],b'F'=>[31,16,16,30,16,16,16],b'G'=>[14,17,16,23,17,17,14],b'H'=>[17,17,17,31,17,17,17],b'I'=>[31,4,4,4,4,4,31],b'J'=>[7,2,2,2,18,18,12],b'K'=>[17,18,20,24,20,18,17],b'L'=>[16,16,16,16,16,16,31],b'M'=>[17,27,21,21,17,17,17],b'N'=>[17,25,21,19,17,17,17],b'O'=>[14,17,17,17,17,17,14],b'P'=>[30,17,17,30,16,16,16],b'Q'=>[14,17,17,17,21,18,13],b'R'=>[30,17,17,30,20,18,17],b'S'=>[15,16,16,14,1,1,30],b'T'=>[31,4,4,4,4,4,4],b'U'=>[17,17,17,17,17,17,14],b'V'=>[17,17,17,17,17,10,4],b'W'=>[17,17,17,21,21,27,17],b'X'=>[17,17,10,4,10,17,17],b'Y'=>[17,17,10,4,4,4,4],b'Z'=>[31,1,2,4,8,16,31],b'0'=>[14,17,19,21,25,17,14],b'1'=>[4,12,4,4,4,4,14],b'2'=>[14,17,1,2,4,8,31],b'3'=>[30,1,1,14,1,1,30],b'4'=>[2,6,10,18,31,2,2],b'5'=>[31,16,16,30,1,1,30],b'6'=>[14,16,16,30,17,17,14],b'7'=>[31,1,2,4,8,8,8],b'8'=>[14,17,17,14,17,17,14],b'9'=>[14,17,17,15,1,1,14],b'/'=>[1,1,2,4,8,16,16],b'-'=>[0,0,0,31,0,0,0],_=>[0;7]}}
fn text(cx:i32,y:i32,s:&str,k:i32,c:u8){let x=cx-(s.len()as i32*6-1)*k/2;for(i,ch)in s.bytes().enumerate(){for(j,r)in glyph(ch.to_ascii_uppercase()).iter().enumerate(){for b in 0..5{if r&(1<<(4-b))!=0{rect(x+(i as i32*6+b)*k,y+j as i32*k,k,k,c);}}}}}
struct S{b:[u8;64],n:usize}impl S{fn new()->Self{Self{b:[0;64],n:0}}fn s(&self)->&str{core::str::from_utf8(&self.b[..self.n]).unwrap_or("")}}impl Write for S{fn write_str(&mut self,s:&str)->core::fmt::Result{if self.n+s.len()>64{return Err(core::fmt::Error)}self.b[self.n..self.n+s.len()].copy_from_slice(s.as_bytes());self.n+=s.len();Ok(())}}
fn num(x:i32,y:i32,label:&str,n:u32,k:i32,c:u8){let mut l=S::new();let _=write!(l,"{} {}",label,n);text(x,y,l.s(),k,c);}
fn button(x:i32,y:i32,w:i32,h:i32,s:&str,on:bool){rect(x+2,y+2,w,h,0);rect(x,y,w,h,if on{20}else{5});rect(x+2,y+2,w-4,h-4,if on{21}else{14});text(x+w/2,y+(h-7)/2,s,1,1);}
fn screen(v:V,g:&Game)->(i32,i32){((v.x-g.cam)as i32,(v.y-g.cam_y)as i32)}
fn body_screen(g:&Game,i:usize)->(i32,i32){let axis=g.p[2].sub(g.p[1]).unit();let side=V::new(-axis.y,axis.x);let d=g.p[i].sub(g.p[1]);let width=d.x*side.x+d.y*side.y;let c=[1.,0.92,0.71,0.38,0.,-0.38,-0.71,-0.92,-1.,-0.92,-0.71,-0.38,0.,0.38,0.71,0.92][(g.twist_phase as usize/64)%16];screen(g.p[i].add(side.mul(width*(c-1.))),g)}
fn limb(g:&Game,a:usize,b:usize,r:i32,c:u8){let(x,y)=body_screen(g,a);let(xx,yy)=body_screen(g,b);line(x,y,xx,yy,r+1,13);line(x,y,xx,yy,r,c);}
fn metal(g:&Game,a:usize,b:usize,r:i32){let(x,y)=body_screen(g,a);let(xx,yy)=body_screen(g,b);line(x,y,xx,yy,r+1,13);line(x,y,xx,yy,r,11);line(x-1,y-1,xx-1,yy-1,(r-1).max(1),12);line(x-1,y-2,xx-1,yy-2,0,20);}
fn gymnast(g:&Game,outfit:u8){
 let (cx,cy)=body_screen(g,1);let (hx,hy)=body_screen(g,2);
 let axis=g.p[2].sub(g.p[1]).unit();let side=V::new(-axis.y,axis.x);
 let q=(g.twist_phase as usize/64)%16;let width=[9,8,6,4,3,4,6,8,9,8,6,4,3,4,6,8][q];
 metal(g,1,4,3);metal(g,4,6,2);metal(g,2,8,3);metal(g,8,10,2);
 // Rectangular rotating torso, with contrasting face and edge to mimic the metallic mannequin.
 let color=[11,21,23,27,30][outfit as usize%5];
 for j in 0..=20{let x=cx+(hx-cx)*j/20;let y=cy+(hy-cy)*j/20;let w=width-if j>17{1}else{0};let dx=(side.x*w as f32)as i32;let dy=(side.y*w as f32)as i32;
 line(x-dx,y-dy,x+dx,y+dy,1,13);line(x-dx+side.x as i32,y-dy+side.y as i32,x+dx-side.x as i32,y+dy-side.y as i32,0,if j<2{20}else{color});
 if j>2&&j<18{line(x-dx,y-dy,x-dx+(side.x*3.)as i32,y-dy+(side.y*3.)as i32,0,12);}
 }
 metal(g,2,7,3);metal(g,7,9,2);metal(g,1,3,3);metal(g,3,5,2);
 let(x,y)=body_screen(g,0);disc(x,y,7,13);disc(x,y,6,11);disc(x-1,y-1,4,12);disc(x-2,y-2,2,20);
 for i in [9,10]{let (x,y)=body_screen(g,i);let j=if i==9{7}else{8};let(kx,ky)=body_screen(g,j);let d=V::new((x-kx)as f32,(y-ky)as f32).unit();let xx=x+(-d.y*7.)as i32;let yy=y+(d.x*7.)as i32;line(x,y,xx,yy,3,13);line(x-1,y-1,xx-1,yy-1,1,12);}
}
fn world(g:&Game){let m=engine::mode(g.map);
 for j in 0..10{let c=32+(j/2)as u8;rect(0,j*24,233,24,c);}
 for i in 0..9{let x=(i*53-g.cam as i32/5).rem_euclid(477)-35;let y=12+(i*37)%101-(g.cam_y as i32/6);rect(x,y,18+i%3*6,3,35);rect(x+4,y-2,12,4,36);rect(x+10,y-4,10,4,36);rect(x-4,y+2,12,2,34);}
 let base=if m==0{167}else{190};let floor=base-g.cam_y as i32;
 if m==0{
 // Raised grey platforms and white posts, like the footage. Draw only the nearby section.
 let j0=g.near_bar();
 for j in j0.saturating_sub(3)..=j0+4{let b=engine::bar(g.map,j,g.tick);let(x,y)=screen(b,g);
 if j%3!=1{let gy=floor-((j%3)as i32)*15;rect(x-38,gy,76,233-gy,38);line(x-38,gy,x+37,gy,1,39);rect(x-38,gy,4,233-gy,8);line(x-26,gy+4,x+5,gy+9,1,28);}
 rect(x-3,y,7,(floor-y).max(0),37);rect(x+2,y,2,(floor-y).max(0),9);line(x-11,y+5,x+9,y-8,2,28);line(x-11,y+4,x+9,y-9,0,9);if g.grip==j as i32{disc(x,y,2,11);}
 }
 }else if m==2{let y=165-g.cam_y as i32;rect(0,y,233,233-y,17);rect(0,y,233,3,19);for i in 0..10{rect((i*27+g.tick as i32/2).rem_euclid(260)-20,y+12+i%3*9,15,2,18);}}
 else{rect(0,floor,233,233-floor,38);rect(0,floor,233,3,39);}
 if m!=0{for j in 0..6{let p=engine::platform(g.map,j,g.tick);let x=(p.x-g.cam)as i32;let y=(p.y-g.cam_y)as i32;if x>250||x+(p.w as i32)< -10{continue}rect(x+3,y+3,p.w as i32,12,28);rect(x,y,p.w as i32,if m==2{5}else{11},38);rect(x,y,p.w as i32,3,39);}}
 if g.splash>0{let(x,y)=screen(g.p[2],g);let t=(45-g.splash)as i32;for j in 0..9{let d=j-4;disc(x+d*(5+t/4),y-t/2+d.abs()*3,2,1);}}
}
fn draw(a:&Api,g:&Game,outfit:u8,slow:bool){world(g);gymnast(g,outfit);rect(52,12,129,23,36);num(116,15,if engine::mode(g.map)==0{"REGRABS"}else{"SCORE"},g.score,1,13);num(86,25,"F",g.flips,1,13);num(149,25,"T",g.twists,1,13);button(31,178,55,29,"ARCH",g.pose==2);button(89,178,55,29,if g.can_release(){"LET GO"}else{"TWIST"},g.twisting);button(147,178,55,29,"TUCK",g.pose==1);let _=slow;if g.dead{rect(59,82,115,42,5);text(116,88,"TRY AGAIN",2,1);text(116,107,"TAP TO RETRY",1,20);}if g.water>0{rect(78,56,77,15,5);text(116,60,if g.water==3{"CLEAN DIVE"}else if g.water==2{"SPLASH"}else{"FLOP"},1,1);}show(a);}
fn menu(a:&Api,best:u32,outfit:u8){rect(0,0,233,233,5);for j in 0..12{rect(0,j*20,233,10,6);}text(116,30,"NOOMI",3,1);text(116,54,"GYM",3,20);let mut g=Game::new(0);g.cam=-54.;g.cam_y=25.;for j in 0..11{g.p[j].y-=2.;}gymnast(&g,outfit);num(116,118,"BEST",best,1,20);button(58,133,117,22,"BARS",false);button(58,160,117,22,"TUMBLING",false);button(58,187,117,22,"WATER",false);button(76,214,81,12,"OUTFIT",false);show(a);}
fn maps(a:&Api,m:u8,i:usize){rect(0,0,233,233,5);text(116,28,match m{0=>"BARS",1=>"TUMBLING",_=>"WATER"},2,1);let g=Game::new(i);rect(30,55,173,95,6);for j in 0..4{let p=engine::platform(i,j,0);let x=40+j as i32*39;let y=98+(p.y as i32%22);rect(x,y,p.w.min(30.)as i32,5,10);if m==0{rect(x,74+j as i32%2*10,17,3,20);rect(x+7,76,2,40,8);}}let _=g;text(116,126,engine::MAP_NAMES[i],1,1);button(39,151,44,24,"PREV",false);button(150,151,44,24,"NEXT",false);button(66,181,101,23,"PLAY",true);button(78,210,77,15,"BACK",false);show(a);}
fn pause(a:&Api,g:&Game){rect(0,0,233,233,5);text(116,39,"PAUSE",3,1);num(116,78,"SCORE",g.score,2,20);button(57,110,119,25,"CONTINUE",true);button(57,143,119,25,"RESTART",false);button(57,176,119,25,"MENU",false);show(a);}
fn store(a:&Api,best:u32,outfit:u8){let mut b=[0;9];b[..4].copy_from_slice(b"NG01");b[4..8].copy_from_slice(&best.to_le_bytes());b[8]=outfit;let _=a.save(&b);}
fn main(a:&'static Api)->i32{let mut b=[0;9];let mut best=0;let mut outfit=0;if a.load(&mut b)==9&& &b[..4]==b"NG01"{best=u32::from_le_bytes([b[4],b[5],b[6],b[7]]);outfit=b[8]%5;}let mut g=Game::new(0);let mut state=0u8;let mut m=0u8;let mut i=0usize;let slow=false;let mut next=a.now();let mut frame=next;let mut phase=0u32;a.keep_screen_on(true);menu(a,best,outfit);
loop{let wait=if state==2{let now=a.now();(next.wrapping_sub(now)as i32).min(frame.wrapping_sub(now)as i32).max(0)as u32}else{u32::MAX};if let Some(e)=a.event(wait){let x=e.x as i32/2;let y=e.y as i32/2;match e.kind{
 BUTTON=>{if state==2{state=3;g.clear_input();pause(a,&g);}else if state==3{state=2;next=a.now();frame=next;invalidate();}else{store(a,best,outfit);a.keep_screen_on(false);return 0;}},
 PAUSE=>{g.clear_input();loop{match a.event(u32::MAX).map(|v|v.kind){Some(RESUME)=>break,Some(BUTTON)=>{store(a,best,outfit);a.keep_screen_on(false);return 0;},_=>{}}}invalidate();next=a.now();frame=next;match state{0=>menu(a,best,outfit),1=>maps(a,m,i),2=>draw(a,&g,outfit,slow),_=>pause(a,&g)}},
 CROWN if state==1=>{let(lo,n)=match m{0=>(0,13),1=>(13,6),_=>(19,2)};i=lo+((i-lo)as i32+e.delta.signum()as i32).rem_euclid(n)as usize;maps(a,m,i);},
 TOUCH_UP if state==2=>{g.clear_input();},
 TOUCH_DOWN=>match state{0=>{if y>=133&&y<209{m=if y<157{0}else if y<184{1}else{2};i=match m{0=>0,1=>13,_=>19};state=1;maps(a,m,i);}else if y>=211{outfit=(outfit+1)%5;store(a,best,outfit);menu(a,best,outfit);}},
 1=>{let(lo,n)=match m{0=>(0,13),1=>(13,6),_=>(19,2)};if (150..176).contains(&y){i=lo+((i-lo)as i32+if x<116{-1}else{1}).rem_euclid(n)as usize;maps(a,m,i);}else if (181..205).contains(&y){g=Game::new(i);state=2;next=a.now();frame=next;invalidate();}else if y>=209{state=0;menu(a,best,outfit);}},
 2=>{if g.dead{g=Game::new(i);next=a.now();frame=next;}else if (178..207).contains(&y){if (31..86).contains(&x){g.pose=2;}else if (89..144).contains(&x){g.third_button();}else if (147..202).contains(&x){g.pose=1;}}else if y<30{g.clear_input();state=3;pause(a,&g);}},
 _=>{if (110..135).contains(&y){state=2;next=a.now();frame=next;invalidate();}else if (143..168).contains(&y){g=Game::new(i);state=2;next=a.now();frame=next;invalidate();}else if (176..201).contains(&y){state=0;menu(a,best,outfit);}}},_=>{}}}
 if state==2{let mut steps=0;while (a.now().wrapping_sub(next)as i32)>=0&&steps<5{g.step();phase+=2;let dt=if phase>=3{phase-=3;17}else{16};next=next.wrapping_add(if slow{dt*2}else{dt});steps+=1;}if steps==5&&(a.now().wrapping_sub(next)as i32)>=0{next=a.now().wrapping_add(17);}if g.score>best{best=g.score;store(a,best,outfit);}if (a.now().wrapping_sub(frame)as i32)>=0{draw(a,&g,outfit,slow);frame=a.now().wrapping_add(16);}}
}
}
}
