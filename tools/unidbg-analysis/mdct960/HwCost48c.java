package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.arm.backend.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import unicorn.Arm64Const;
import java.io.File;
import java.nio.file.*;

/** Dump all 48k UpdateBandIdAndSF candidate SF arrays, fixed weight vector, and computed cost. */
public class HwCost48c extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m;
 private long base; private int frame=0, hit=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public HwCost48c(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.c48c").addBackendFactory(new Unicorn2Factory(true)).build();
  Memory mm=e.getMemory(); mm.setLibraryResolver(new AndroidResolver(23));
  m=e.loadLibrary(new File(so),true); base=m.base;
  buf=mm.malloc(0x40000,true).getPointer(); inPcm=mm.malloc(0x40000,true).getPointer(); outPcm=mm.malloc(0x40000,true).getPointer();
 }
 static long rb(Backend b,int r){return ((Number)b.reg_read(r)).longValue();}
 private int[] s16(long p,int n){byte[] raw=e.getBackend().mem_read(p,n*2+4);int[] a=new int[n];for(int k=0;k<n;k++)a[k]=(short)((raw[k*2]&0xff)|((raw[k*2+1]&0xff)<<8));return a;}
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae){frame++;hit=0;}}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long addr,int size,Object u){
   if(addr-base!=0x1da08L || frame>3) return;
   int k=hit++;
   long x19=rb(b,Arm64Const.UC_ARM64_REG_X19), x25=rb(b,Arm64Const.UC_ARM64_REG_X25),
        x26=rb(b,Arm64Const.UC_ARM64_REG_X26), x28=rb(b,Arm64Const.UC_ARM64_REG_X28);
   int thr=(int)(rb(b,Arm64Const.UC_ARM64_REG_W23)&0xffffffff);
   int nb=s16(x25,1)[0];
   int[] sf=s16(x26+x28,32);
   int[] wt=s16(x19+0x98,32);
   long cost=0;for(int i=0;i<nb;i++){int v=sf[i]>thr?sf[i]:thr;cost+=(long)v*wt[i];}
   StringBuilder sb=new StringBuilder();
   for(int i=0;i<nb;i++)sb.append(sf[i]).append(",");
   System.out.printf("C48C F%d #%d thr=%d nb=%d x28=%d cost=%d sf=%s%n",frame-1,k,thr,nb,x28,cost,sb);
   if(k==0){StringBuilder wb=new StringBuilder();for(int i=0;i<32;i++)wb.append(wt[i]).append(",");System.out.println("C48W "+wb);}
  }public void onAttach(UnHook h){}public void detach(){}},base+0x1da08L,base+0x1da08L,null);
 }
 public void run(String pcm,int rate,int N,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=N*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int fi=0;fi<frames&&(fi+1)*per<=all.length;fi++){inPcm.write(0,all,fi*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{HwCost48c h=new HwCost48c(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]),Integer.parseInt(a[4]),Integer.parseInt(a[5]));h.e.close();}
}
