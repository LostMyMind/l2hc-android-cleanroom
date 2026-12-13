package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.hook.hookzz.*;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;

import java.io.File;

// Read pointer tables from the loaded module's memory (resolved relocations).
public class L2hcDumpTable extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    public L2hcDumpTable(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.dumptable")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
    }
    public void run() {
        long psfAddr = module.findSymbolByName("PackScaleFactor", false).getAddress();
        long base = psfAddr - 0x209a8L;
        System.out.printf("module base = %#x (PackSF=%#x)%n", base, psfAddr);
        // adrp target 0x34000 + 0xde0 -> pointer to SF diff table (relative to module base)
        long ptrAddr = base + 0x34000 + 0xde0;
        UnidbgPointer pp = UnidbgPointer.pointer(emulator, ptrAddr);
        if (pp == null) { System.out.println("PTR_NULL"); return; }
        long tableAddr = pp.getLong(0);
        System.out.printf("SF diff table ptr @%#x = %#x%n", ptrAddr, tableAddr);
        UnidbgPointer tbl = UnidbgPointer.pointer(emulator, tableAddr);
        if (tbl == null) { System.out.println("TBL_NULL"); return; }
        StringBuilder sb = new StringBuilder("SFDIFF_TABLE:");
        for (int i = 0; i < 7; i++) {
            int code = tbl.getShort(i*6+2) & 0xffff;
            int len  = tbl.getShort(i*6+4) & 0xffff;
            sb.append("d").append(i).append("=").append(code).append("/").append(len).append(",");
        }
        System.out.println(sb);
    }
    public static void main(String[] args) throws Exception {
        L2hcDumpTable h = new L2hcDumpTable(args[0]);
        h.run();
        h.emulator.close();
    }
}
