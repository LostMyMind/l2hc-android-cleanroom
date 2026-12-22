package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer; import com.github.unidbg.Symbol;
import unicorn.Arm64Const; import java.io.*; import java.nio.file.*;
public class QCodeHook2 extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m; private long base; private int frame=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public QCodeHook2(String so){e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.qc2").addBackendFactory(new Unicorn2Factory(true)).build();Memory mm=e.getMemory();mm.setLibraryResolver(new AndroidResolver(23));m=e.loadLibrary(new File(so),true);base=m.base;buf=mm.malloc(0x40000,true).getPointer();inPcm=mm.malloc(0x40000,true).getPointer();outPcm=mm.malloc(0x40000,true).getPointer();}
 long rb(Backend b,int r){return b.reg_read(r).longValue();}
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae)frame++;}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  // PASS1 MSB Huffman bl @0x21604
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){
    if(a-base!=0x21604L||frame!=3)return;
    try{ long x21=rb(b,Arm64Const.UC_ARM64_REG_X21),x24=rb(b,Arm64Const.UC_ARM64_REG_X24);
      int q=e.getMemory().pointer(x21).share(x24*4).getInt(0);
      long code=rb(b,Arm64Const.UC_ARM64_REG_X0)&0xffff,len=rb(b,Arm64Const.UC_ARM64_REG_X2)&0xffff;
      System.out.printf("P1 q=%d code=%d len=%d%n",q,code,len);
    }catch(Throwable t){}
  }public void onAttach(UnHook h){}public void detach(){}},base+0x21604L,base+0x21604L,null);
  // PASS2 LSB bl @0x21694
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){
    if(a-base!=0x21694L||frame!=3)return;
    try{ long x25=rb(b,Arm64Const.UC_ARM64_REG_X25);
      long val=rb(b,Arm64Const.UC_ARM64_REG_X0)&0xffff,len=rb(b,Arm64Const.UC_ARM64_REG_X2)&0xffff;
      System.out.printf("P2 idx=%d val=%d len=%d%n",x25,val,len);
    }catch(Throwable t){}
  }public void onAttach(UnHook h){}public void detach(){}},base+0x21694L,base+0x21694L,null);
 }
 public void run(String pcm,int rate,int N,int br,int frames)throws Exception{
  byte[] all=Files.readAllBytes(Paths.get(pcm));
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=N*2*3;
  for(int f=0;f<frames&&(f+1)*per<=all.length;f++){inPcm.write(0,all,f*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{QCodeHook2 h=new QCodeHook2(a[0]);h.run(a[1],96000,960,96,5);h.e.close();}
}
