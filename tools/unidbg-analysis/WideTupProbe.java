package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer; import com.github.unidbg.Symbol;
import unicorn.Arm64Const; import java.io.*; import java.nio.file.*;
/** Dump Pack1TupThree (0x21538) config struct for wide frames. */
public class WideTupProbe extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m; private long base; private int frame=0,n=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public WideTupProbe(String so){e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.wideprobe").addBackendFactory(new Unicorn2Factory(true)).build();Memory mm=e.getMemory();mm.setLibraryResolver(new AndroidResolver(23));m=e.loadLibrary(new File(so),true);base=m.base;buf=mm.malloc(0x40000,true).getPointer();inPcm=mm.malloc(0x40000,true).getPointer();outPcm=mm.malloc(0x40000,true).getPointer();}
 long rb(Backend b,int r){return b.reg_read(r).longValue();}
 private String shorts(long p,int cnt){if(p==0||p<0x1000)return "NULL";try{UnidbgPointer q=e.getMemory().pointer(p);StringBuilder s=new StringBuilder();for(int i=0;i<cnt;i++)s.append(q.share(i*2).getShort(0)&0xffff).append(",");return s.toString();}catch(Throwable t){return "ERR";}}
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae)frame++;}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  long off=0x21538L;  // Pack1TupThree
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){
    if(a-base!=off)return; if(frame!=3)return; n++; if(n>2)return;
    try{ long x0=rb(b,Arm64Const.UC_ARM64_REG_X0), x1=rb(b,Arm64Const.UC_ARM64_REG_X1), x2=rb(b,Arm64Const.UC_ARM64_REG_X2);
     System.out.printf("WT frame=%d n=%d x0=%x x1=%x x2=%x%n",frame,n,x0,x1,x2);
     for(long pp : new long[]{x0,x1,x2}){ if(pp>0x1000){UnidbgPointer cp=e.getMemory().pointer(pp);
       for(int off=0;off<0x40;off+=8){long pv=cp.getLong(off);if(pv>0x1000)System.out.println("  ptr@"+Long.toHexString(pp)+"+"+Integer.toHexString(off)+" -> "+Long.toHexString(pv)+" : "+shorts(pv,36));}
     }}
    }catch(Throwable t){System.out.println("WT ERR "+t);}
  }public void onAttach(UnHook h){}public void detach(){}},base+off,base+off,null);
 }
 public void run(String pcm,int rate,int N,int br,int frames)throws Exception{
  byte[] all=Files.readAllBytes(Paths.get(pcm));
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=N*2*3;
  for(int f=0;f<frames&&(f+1)*per<=all.length;f++){inPcm.write(0,all,f*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{WideTupProbe h=new WideTupProbe(a[0]);h.run(a[1],96000,960,96,Integer.parseInt(a[2]));h.e.close();}
}
