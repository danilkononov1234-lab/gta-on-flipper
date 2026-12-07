// Native 2-D articulated gymnast. Coordinates in logical pixels, one tick = 1/60 s.
pub const N:usize=11;
#[derive(Clone,Copy,Debug)] pub struct V{pub x:f32,pub y:f32}
impl V{pub const fn new(x:f32,y:f32)->Self{Self{x,y}} pub fn add(self,b:Self)->Self{Self::new(self.x+b.x,self.y+b.y)} pub fn sub(self,b:Self)->Self{Self::new(self.x-b.x,self.y-b.y)} pub fn mul(self,k:f32)->Self{Self::new(self.x*k,self.y*k)} pub fn len2(self)->f32{self.x*self.x+self.y*self.y} pub fn unit(self)->Self{self.mul(1.0/sqrt(self.len2()).max(0.001))}}
fn sqrt(x:f32)->f32{if x<=0.0{return 0.0}let mut v=f32::from_bits((x.to_bits()>>1)+0x1fc00000);v=(v+x/v)*0.5;(v+x/v)*0.5}
#[derive(Clone,Copy)] pub struct Platform{pub x:f32,pub y:f32,pub w:f32,pub kind:u8}
pub const LINKS:[(usize,usize,f32);10]=[(0,1,12.),(1,2,18.),(1,3,13.),(1,4,13.),(3,5,13.),(4,6,13.),(2,7,15.),(2,8,15.),(7,9,15.),(8,10,15.)];
pub const MAP_NAMES:[&str;21]=["Classic","Indoors","The W","Trampoline","New Classic","Diamond","Ladders","Old Classic","Spikes","Gears","City","Workout Park","Egon's Dream","Flat","Precisions","Boxes","Platforms","Ramps","Moving Blocks","Diving Platforms","Lagoon"];
pub fn mode(map:usize)->u8{if map<13{0}else if map<19{1}else{2}}
pub fn bar(map:usize,i:usize,t:u32)->V{let base=match map{1=>43.,2=>35.,3=>65.,4=>40.,5=>40.,6=>33.,7=>48.,8=>42.,9=>44.,10=>55.,11=>65.,12=>30.,_=>45.};let gap=match map{2|5=>86.,6=>65.,9=>92.,10=>95.,_=>78.};let off=match map{2=>[0.,28.,0.,28.,0.][i%5],5=>[22.,0.,22.,44.,22.][i%5],6=>((i%4)as f32)*16.,9=>triangle(t.wrapping_add(i as u32*31),120)*18.,_=>((i*17+map*13)%3)as f32*9.};V::new(62.+i as f32*gap,base+off)}
fn triangle(t:u32,period:u32)->f32{let q=(t%period)as f32/(period as f32);1.-4.*(q-0.5).abs()}
pub fn platform(map:usize,i:usize,t:u32)->Platform{let (y,w,k)=match map{13=>(154.,86.,0),14=>(146.-(i%3)as f32*11.,32.,0),15=>(154.-(i%3)as f32*19.,49.,0),16=>(143.-(i%3)as f32*16.,58.,0),17=>(154.-(i%4)as f32*9.,62.,2),18=>(144.+triangle(t+i as u32*33,160)*16.,55.,0),19=>(65.+(i%3)as f32*21.,39.,1),20=>(91.+(i%3)as f32*12.,45.,1),3=>(148.,70.,1),_=>(154.,70.,0)};Platform{x:25.+i as f32*84.,y,w,kind:k}}
pub struct Game{pub p:[V;N],pub old:[V;N],pub map:usize,pub tick:u32,pub grip:i32,pub cooldown:u16,pub pose:u8,pub score:u32,pub flips:u32,pub landed:u32,pub water:u32,pub cam:f32,pub cam_y:f32,pub dead:bool,pub grounded:bool,pub splash:u8,pub dir:f32,pub twisting:bool,pub twist_phase:u16,pub twist_speed:u16,pub twists:u32,swing:V,omega:f32,angle:V,turn:f32,ground_ticks:u8}
impl Game{
 pub fn new(map:usize)->Self{let map=map.min(20);let b=bar(map,0,0);let base=if mode(map)==0{b}else{V::new(62.,if mode(map)==2{platform(map,0,0).y-72.}else{77.})};let offsets=[(0.,14.),(0.,26.),(0.,44.),(-4.,13.), (4.,13.),(-2.,0.),(2.,0.),(-5.,59.),(5.,59.),(-6.,74.),(6.,74.)];let mut p=[V::new(0.,0.);N];for i in 0..N{p[i]=base.add(V::new(offsets[i].0,offsets[i].1));}
 if mode(map)!=0{p[0]=base.add(V::new(0.,0.));p[1]=base.add(V::new(0.,12.));p[2]=base.add(V::new(0.,30.));p[3]=base.add(V::new(-8.,22.));p[4]=base.add(V::new(8.,22.));p[5]=base.add(V::new(-10.,35.));p[6]=base.add(V::new(10.,35.));p[7]=base.add(V::new(-4.,45.));p[8]=base.add(V::new(4.,45.));p[9]=base.add(V::new(-4.,60.));p[10]=base.add(V::new(4.,60.));}
 let mut old=p; if mode(map)==0{for j in 0..N{if j!=5&&j!=6{old[j].x-=0.55;}}}
 Self{p,old,map,tick:0,grip:if mode(map)==0{0}else{-1},cooldown:0,pose:0,score:0,flips:0,landed:0,water:0,cam:0.,cam_y:0.,dead:false,grounded:false,splash:0,dir:1.,twisting:false,twist_phase:0,twist_speed:0,twists:0,swing:V::new(0.,1.),omega:0.047,angle:V::new(0.,1.),turn:0.,ground_ticks:0}}
 pub fn near_bar(&self)->usize{((self.p[2].x-62.).max(0.)/(bar(self.map,1,0).x-62.))as usize}
 pub fn can_release(&self)->bool{self.grip>=0||self.grounded||self.ground_ticks>0}
 pub fn third_button(&mut self){if self.dead{return}if self.can_release(){self.release();}else if self.water==0{self.twisting=true;}}
 pub fn clear_input(&mut self){self.pose=0;self.twisting=false;}
 pub fn release(&mut self){if self.dead{return}if self.grip>=0{self.grip=-1;self.cooldown=12;self.twist_phase=0;self.twist_speed=0;self.twisting=false;}else if self.grounded||self.ground_ticks>0{for i in 0..N{self.old[i].y=self.p[i].y+3.8;self.old[i].x=self.p[i].x-self.dir*2.4;}self.grounded=false;self.ground_ticks=0;self.twist_phase=0;self.twist_speed=0;self.twisting=false;self.cooldown=10;self.turn=0.;}}
 // Constrained pendulum with continuous angular momentum. Joint poses shorten or extend the lever.
 fn held_step(&mut self){
 let b=bar(self.map,self.grip as usize,self.tick);
 let u=self.swing;
 
 let drive=if self.pose==1{0.0018}else if self.pose==2{-0.0014}else{0.00025};
 self.omega=(self.omega-u.x*0.0032+drive).clamp(-0.155,0.155)*0.9995;
 let tangent=V::new(u.y,-u.x);
 self.swing=u.add(tangent.mul(self.omega)).unit();
 let u=self.swing;let side=V::new(u.y,-u.x);
 let chest=b.add(u.mul(25.));let hip=chest.add(u.mul(18.));
 let bend:f32=if self.pose==1{0.83}else if self.pose==2{-0.28}else{0.05};
 let leg=u.mul(1.-bend.abs()*0.55).add(side.mul(bend)).unit();
 let knee=hip.add(leg.mul(15.));let foot=knee.add(if self.pose==1{u.mul(-0.78).add(side.mul(0.62)).mul(15.)}else{leg.mul(15.)});
 let hand_a=b.add(side.mul(-2.));let hand_b=b.add(side.mul(2.));
 let next=[chest.sub(u.mul(12.)),chest,hip,b.add(u.mul(12.)).add(side.mul(-4.)),b.add(u.mul(12.)).add(side.mul(4.)),hand_a,hand_b,knee.add(side.mul(-3.)),knee.add(side.mul(3.)),foot.add(side.mul(-3.)),foot.add(side.mul(3.))];
 for i in 0..N{self.old[i]=self.p[i];self.p[i]=next[i];}
 self.grounded=false;self.ground_ticks=0;
 self.angle=u;self.turn=0.;self.twisting=false;self.twist_phase=0;self.twist_speed=0;
 self.cam+=(self.p[2].x-116.-self.cam)*0.12;self.cam_y+=((self.p[2].y-103.).clamp(-100.,55.)-self.cam_y)*0.10;

 }
 fn pin(&mut self){if self.grip>=0{let b=bar(self.map,self.grip as usize,self.tick);self.p[5]=b.add(V::new(-2.,0.));self.p[6]=b.add(V::new(2.,0.));}}
 fn pair(&mut self,a:usize,b:usize,len:f32){let d=self.p[b].sub(self.p[a]);let mag=sqrt(d.len2()).max(0.01);let fix=d.mul((mag-len)/mag);let pa=self.grip>=0&&(a==5||a==6);let pb=self.grip>=0&&(b==5||b==6);if !pa&&!pb{self.p[a]=self.p[a].add(fix.mul(0.5));self.p[b]=self.p[b].sub(fix.mul(0.5));}else if pa&&!pb{self.p[b]=self.p[b].sub(fix);}else if !pa&&pb{self.p[a]=self.p[a].add(fix);}}
 fn aim(&mut self,i:usize,target:V,k:f32){if self.grip>=0&&(i==5||i==6){return}self.p[i]=self.p[i].add(target.sub(self.p[i]).mul(k));}
 fn joints(&mut self){let axis=self.p[2].sub(self.p[1]).unit();let side=V::new(axis.y,-axis.x).mul(self.dir);let hip=self.p[2];let chest=self.p[1];let (bend,leg,arm)=match self.pose{1=>(-0.82,0.30,0.55),2=>(0.36,0.96,-0.75),3=>(-0.35,0.75,0.10),_=>(0.,1.,-0.75)};let knee=hip.add(axis.mul(15.*leg)).add(side.mul(15.*bend));let foot=knee.add(axis.mul(15.*if self.pose==1{-0.30}else{0.92})).add(side.mul(if self.pose==1{13.}else{3.*bend}));self.aim(7,knee.add(side.mul(-2.)),0.16);self.aim(8,knee.add(side.mul(2.)),0.16);self.aim(9,foot.add(side.mul(-3.)),0.14);self.aim(10,foot.add(side.mul(3.)),0.14);self.aim(0,chest.sub(axis.mul(12.)),0.24);
 if self.grip<0{let elbow=chest.add(axis.mul(13.*arm)).add(side.mul(if self.pose==1{-9.}else{5.}));let hand=elbow.add(axis.mul(if self.pose==1{9.}else{-12.})).add(side.mul(if self.pose==1{7.}else{4.}));self.aim(3,elbow.add(side.mul(-3.)),0.12);self.aim(4,elbow.add(side.mul(3.)),0.12);self.aim(5,hand.add(side.mul(-3.)),0.13);self.aim(6,hand.add(side.mul(3.)),0.13);}}
 pub fn step(&mut self){if self.dead{return}self.tick=self.tick.wrapping_add(1);if self.cooldown>0{self.cooldown-=1}if self.splash>0{self.splash-=1}if self.grip<0&&!self.grounded&&self.water==0{if self.twisting{self.twist_speed=(self.twist_speed+5).min(55);}else{self.twist_speed=self.twist_speed.saturating_sub(4);}let p=self.twist_phase+self.twist_speed;if p>=1024{self.twists=self.twists.saturating_add(1);}self.twist_phase=p%1024;}else{self.twist_phase=0;self.twist_speed=0;self.twisting=false;}let m=mode(self.map);if m==0&&self.grip>=0{self.held_step();return}let axis=self.p[2].sub(self.p[1]).unit();let perp=V::new(-axis.y,axis.x);let rot=if self.pose==1{0.12}else if self.pose==2{-0.09}else if self.pose==3{0.06}else{0.};
 for i in 0..N{let cur=self.p[i];let mut vel=cur.sub(self.old[i]).mul(0.996);vel.x=vel.x.clamp(-8.,8.);vel.y=vel.y.clamp(-8.,8.);self.old[i]=cur;let mut acc=V::new(0.,0.105);if self.grip>=0{let swing=self.p[2].x-bar(self.map,self.grip as usize,self.tick).x;let push=if self.pose==1{0.14}else if self.pose==2{-0.12}else{0.015};acc.x+=push+if swing>0.{0.01}else{-0.01};}else{let r=cur.sub(self.p[2]);acc=acc.add(V::new(-r.y,r.x).mul(rot*0.045));if self.grounded&&self.pose==2{acc.x+=0.08*self.dir;}}
 self.p[i]=cur.add(vel).add(acc);}
 self.grounded=false;for _ in 0..6{self.pin();self.joints();for &(a,b,l) in &LINKS{self.pair(a,b,l);}self.pin();
 if m!=2{for i in 0..N{let mut floor=if m==0{167.}else{190.};for j in 0..6{let pl=platform(self.map,j,self.tick);if self.p[i].x>=pl.x&&self.p[i].x<=pl.x+pl.w&&self.old[i].y<=pl.y+5.{floor=floor.min(pl.y);}}
 if self.p[i].y>floor-2.{let v=self.p[i].sub(self.old[i]);self.p[i].y=floor-2.;self.old[i].y=self.p[i].y+v.y.max(0.)*0.12;self.old[i].x=self.p[i].x-v.x*0.82;if i>=9{self.grounded=true;}}}}
 else{for i in 0..N{for j in 0..6{let pl=platform(self.map,j,self.tick);if self.p[i].x>=pl.x&&self.p[i].x<=pl.x+pl.w&&self.old[i].y<=pl.y+4.&&self.p[i].y>pl.y-2.{self.p[i].y=pl.y-2.;self.old[i].y=self.p[i].y;if i>=9{self.grounded=true;}}}}}
 }
 if self.grounded{if self.ground_ticks==0&&self.tick>20&&self.grip<0{self.landed+=1;if self.p[0].y<self.p[2].y&&self.p[2].y<self.p[9].y{self.score+=1;}}self.ground_ticks=8;}else{self.ground_ticks=self.ground_ticks.saturating_sub(1);}
 if m==0&&self.grip<0&&self.cooldown==0{let j0=self.near_bar();for j in j0.saturating_sub(2)..=j0+3{let b=bar(self.map,j,self.tick);if self.p[5].sub(b).len2()<100.||self.p[6].sub(b).len2()<100.{self.grip=j as i32;self.score+=1;let arm=self.p[2].sub(b);self.swing=arm.unit();let v=self.p[2].sub(self.old[2]);self.omega=((v.x*self.swing.y-v.y*self.swing.x)/44.).clamp(-0.14,0.14);if self.omega.abs()<0.018{self.omega=if v.x<0.{-0.025}else{0.025};}self.pin();self.old[5]=self.p[5];self.old[6]=self.p[6];self.turn=0.;self.twist_phase=0;self.twist_speed=0;self.twisting=false;break}}}
 let next=self.p[2].sub(self.p[1]).unit();if self.grip<0&&!self.grounded{let cross=self.angle.x*next.y-self.angle.y*next.x;self.turn+=cross;if self.turn.abs()>5.5{self.flips+=1;self.turn=0.;}}else{self.turn=0.;}self.angle=next;
 if m==2&&self.p[2].y>165.{if self.water==0{self.water=if next.y.abs()>0.85{3}else if next.y.abs()>0.4{2}else{1};self.score+=self.water;self.splash=45;}for i in 0..N{self.old[i]=self.p[i].sub(self.p[i].sub(self.old[i]).mul(0.88));self.p[i].y-=if self.pose==2{0.42}else{0.12};}}
 self.cam+=((self.p[2].x-116.).max(-70.)-self.cam)*0.12;
 self.cam_y+=((self.p[2].y-105.).clamp(-90.,25.)-self.cam_y)*0.09;
 if self.p[2].x< -110.||(m!=0&&self.p[2].x>650.)||self.p[2].y>270.||self.p[2].y< -250.||(!self.p[2].x.is_finite()){self.dead=true}
 let _=perp;
 }
}
#[cfg(test)]mod tests{use super::*;#[test]fn all_maps_stable(){for map in 0..21{let mut g=Game::new(map);for t in 0..600{g.pose=((t/45)%4)as u8;if t%83==0{g.release()}g.step();for p in g.p{assert!(p.x.is_finite()&&p.y.is_finite());}if g.dead{g=Game::new(map);}}}}#[test]fn release_and_motion(){let mut g=Game::new(0);for _ in 0..45{g.step()}let y=g.p[2].y;g.release();assert_eq!(g.grip,-1);for _ in 0..15{g.step()}assert!((g.p[2].y-y).abs()>0.1);}}

#[cfg(test)]mod twist_tests{use super::*;#[test]fn third_button_switches(){let mut g=Game::new(0);assert!(g.can_release());g.third_button();assert_eq!(g.grip,-1);assert!(!g.twisting);g.third_button();assert!(g.twisting);g.step();assert!(g.twist_phase>0);g.clear_input();assert!(!g.twisting);}}
