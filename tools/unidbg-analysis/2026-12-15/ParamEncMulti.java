package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import java.io.File;
import java.io.ByteArrayOutputStream;

/** Encode several deterministic frames with one state and concatenate output frames. */
public class ParamEncMulti extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;

    public ParamEncMulti(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.pencmulti")
            .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        buf = m.malloc(0x20000, true).getPointer();
        inPcm = m.malloc(0x20000, true).getPointer();
        outPcm = m.malloc(0x20000, true).getPointer();
    }

    static int sample(int frame, int ch, int i) {
        int v = (frame + 1) * 10000 + ch * 300000 + i * 13;
        return v > 7000000 ? 7000000 : v;
    }
    static void put24(byte[] pcm, int i, int ch, int v) {
        int o = i * 6 + ch * 3;
        pcm[o] = (byte) v; pcm[o + 1] = (byte) (v >> 8); pcm[o + 2] = (byte) (v >> 16);
    }

    public void run(int rate, int N, int br, int frames, String outPath) throws Exception {
        UnidbgPointer p = (UnidbgPointer) buf.share(0);
        p.setInt(0, rate); p.setShort(4,(short)24); p.setShort(6,(short)2);
        p.setShort(8,(short)N); p.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false);
        Symbol ini=module.findSymbolByName("AudioL2hcEncInit",false);
        Symbol sp=module.findSymbolByName("AudioL2hcEncSetParam",false);
        Symbol ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer zp=(UnidbgPointer)buf.share(0x100); gs.call(emulator,zp); int sz=zp.getInt(0);
        UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer st=(UnidbgPointer)buf.share(0x200); ini.call(emulator,st,blk,sz);
        sp.call(emulator,st.getLong(0),p);
        long state=st.getLong(0);
        byte[] pcm=new byte[N*2*3];
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        ByteArrayOutputStream all=new ByteArrayOutputStream();
        for(int f=0; f<frames; f++) {
            for(int i=0;i<N;i++){ put24(pcm,i,0,sample(f,0,i)); put24(pcm,i,1,sample(f,1,i)); }
            inPcm.write(0,pcm,0,pcm.length);
            io.setLong(0,inPcm.peer); io.setInt(8,pcm.length);
            io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
            int rc=ap.call(emulator,state,io).intValue();
            int nb=io.getInt(0x18);
            if(rc!=0 || nb<=0) throw new RuntimeException("apply f="+f+" rc="+rc+" nb="+nb);
            byte[] frame=new byte[nb]; outPcm.read(0,frame,0,nb); all.write(frame);
            System.out.println("FRAME#"+f+" bytes="+nb);
        }
        java.io.FileOutputStream fos=new java.io.FileOutputStream(outPath); fos.write(all.toByteArray()); fos.close();
    }

    public static void main(String[] a) throws Exception {
        ParamEncMulti h=new ParamEncMulti(a[0]);
        int rate=Integer.parseInt(a[2]), N=Integer.parseInt(a[3]), frames=Integer.parseInt(a[4]);
        h.run(rate,N,320,frames,a[1]);
        h.emulator.close();
    }
}
