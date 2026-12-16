package com.github.unidbg.l2hc;

import com.github.unidbg.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import unicorn.Arm64Const;
import com.github.unidbg.arm.backend.Backend;
import com.github.unidbg.arm.backend.CodeHook;
import com.github.unidbg.arm.backend.UnHook;
import java.io.File;
import java.nio.file.*;

public class SfArrayDumpRate extends AbstractJni {
    private final AndroidEmulator emulator;
    private final com.github.unidbg.Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int frame = 0;

    public SfArrayDumpRate(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.sfa")
                .addBackendFactory(new Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        buf = m.malloc(0x40000, true).getPointer();
        inPcm = m.malloc(0x40000, true).getPointer();
        outPcm = m.malloc(0x40000, true).getPointer();
    }

    public void hooks() {
        long base = module.base;
        // CountBitsSF entry 0x1f03c: x0 = SF array ptr for one channel
        emulator.getBackend().hook_add_new(new CodeHook() {
            int cnt = 0;
            public void hook(Backend b, long addr, int size, Object u) {
                if (addr - base != 0x1f03cL || frame > 5) return;
                try {
                    long x0 = ((Number)b.reg_read(Arm64Const.UC_ARM64_REG_X0)).longValue();
                    UnidbgPointer p = emulator.getMemory().pointer(x0);
                    StringBuilder sb = new StringBuilder();
                    // SF array starts at +8 (from disasm [x15,#0x8]/[x15,#0xa])
                    for (int i = 0; i < 32; i++) sb.append(p.getShort(8 + i*2)).append(",");
                    System.out.println("F"+frame+" SFARR call"+cnt+": "+sb);
                    cnt++;
                } catch (Throwable t) { System.out.println("ERR "+t); }
            }
            public void onAttach(UnHook u) {} public void detach() {}
        }, base + 0x1f03cL, base + 0x1f03cL, null);
    }

    public void run(String pcmPath, int rate, int N, int br, int frames) throws Exception {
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
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        int per=N*2*3;
        byte[] all=Files.readAllBytes(Paths.get(pcmPath));
        for (frame=0; frame<frames && frame*per+per<=all.length; frame++) {
            inPcm.write(0, all, frame*per, per);
            io.setLong(0,inPcm.peer); io.setInt(8,per);
            io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
            ap.call(emulator,state,io).intValue();
        }
    }

    public static void main(String[] a) throws Exception {
        SfArrayDumpRate h = new SfArrayDumpRate(a[0]);
        h.hooks();
        int br = a.length>3 ? Integer.parseInt(a[3]) : 320;
        h.run(a[1], 96000, 960, br, 3);
        h.emulator.close();
    }
}
