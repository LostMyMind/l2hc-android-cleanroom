package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;

import java.io.File;

public class L2hcProbe extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;

    public L2hcProbe(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.probe")
                .addBackendFactory(new Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 1) {
            System.err.println("usage: L2hcProbe <libl2hcV2.so path>");
            System.exit(2);
        }
        L2hcProbe probe = new L2hcProbe(args[0]);
        System.out.println("module base = 0x" + Long.toHexString(probe.module.base));

        // List target symbols with addresses.
        String[] syms = {
            "AudioL2hcEncGetSize", "AudioL2hcEncInit", "AudioL2hcEncSetParam", "AudioL2hcEncApply",
            "FillMDCTZeroBand", "CheckFillMDCTZeroBand", "RankBandMDCTRes", "EncodeMDCT"
        };
        for (String s : syms) {
            Symbol sym = probe.module.findSymbolByName(s, false);
            System.out.printf("SYM %-24s = %s%n", s,
                sym == null ? "NOT FOUND" : "0x" + Long.toHexString(sym.getAddress() - probe.module.base));
        }

        // Sanity: call AudioL2hcEncGetSize(uint32_t* out).
        try {
            com.github.unidbg.pointer.UnidbgPointer out =
                probe.emulator.getMemory().malloc(16, true).getPointer();
            Symbol gs = probe.module.findSymbolByName("AudioL2hcEncGetSize", false);
            Number rc = gs.call(probe.emulator, out);
            System.out.println("AudioL2hcEncGetSize rc=" + rc + " size=" + out.getInt(0));
        } catch (Throwable t) {
            System.out.println("GetSize call FAILED: " + t);
        }
        probe.emulator.close();
    }
}
