package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.arm.backend.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import com.github.unidbg.hook.hookzz.*;
import java.io.File; import java.nio.file.*;
/** Dump every QuantMDCT call for F14 at 96000/N960/960kbps. */
public class HwQ960 extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m; private long base;
 private int frame=0, qcall=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public HwQ960(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.q960").addBackendFactory(new Unicorn2Factory(true)).build();
  Memory mm=e.getMemory(); mm.setLibraryResolver(new AndroidResolver(23));
  m=e.loadLibrary(new File(so),true); base=m.base;
  buf=mm.malloc(0x40000,true).getPointer(); inPcm=mm.malloc(0x40000,true).getPointer(); outPcm=mm.malloc(0x40000,true).getPointer();
 }
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae){frame++;qcall=0;}}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  IHookZz hz=HookZz.getInstance(e); final long[] bnds={0};
  hz.wrap(m.findSymbolByName("QuantMDCT",false), new WrapCallback<HookZzArm64RegisterContext>(){
   public void preCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){bnds[0]=c.getLongArg(3);}
   public void postCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){
    int k=qcall++;
    if(frame!=15) return;
    if(bnds[0]==0) return;
    UnidbgPointer bp=e.getMemory().pointer(bnds[0]); if(bp==null)return;
    long qp=bp.getLong(0); if(qp==0)return;
    UnidbgPointer q=e.getMemory().pointer(qp);
    System.out.printf("Q960 F14 #%d x3=%x qp=%x q0=%d q59=%d q60=%d%n",k,bnds[0],qp,q.getInt(0),q.getInt(59*4),q.getInt(60*4));
    if(k==0||k==1){StringBuilder sb=new StringBuilder();for(int i=0;i<960;i++)sb.append(q.getInt(i*4)).append(",");
     try{Files.write(Paths.get("/tmp/hwq960_F14_c"+k+".csv"),sb.toString().getBytes());}catch(Exception ex){}}
   }
  });
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int fi=0;fi<frames&&(fi+1)*per<=all.length;fi++){inPcm.write(0,all,fi*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{HwQ960 h=new HwQ960(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.e.close();}
}
