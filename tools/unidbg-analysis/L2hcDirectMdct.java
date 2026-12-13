package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;

import java.io.File;
import java.nio.file.Files;
import java.nio.file.Paths;

// Directly call Huawei Mdct(out, in, config) with a controlled input buffer.
public class L2hcDirectMdct extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf;

    public L2hcDirectMdct(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.directmdct")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x40000, true).getPointer();
    }

    public void run(String timeCsv) throws Exception {
        String[] parts = Files.readAllLines(Paths.get(timeCsv)).get(0).split(",");
        int n = Math.min(1920, parts.length);
        UnidbgPointer in = (UnidbgPointer) buf.share(0x0000);
        for (int i = 0; i < n; i++) in.setFloat(i*4, Float.parseFloat(parts[i]));
        for (int i = n; i < 1920; i++) in.setFloat(i*4, 0f);

        // Build config: needs N=960 at +0, twiddle ptr at +8, workbuf at +0x10
        // Get twiddle table address via InitMDCT(config, 960)
        UnidbgPointer config = (UnidbgPointer) buf.share(0x4000);
        Symbol initMdct = module.findSymbolByName("InitMDCT", false);
        initMdct.call(emulator, config, 960);
        System.out.printf("config N=%d twiddle=%#x%n", config.getShort(0), config.getLong(8));
        // work buffer: allocate after config
        UnidbgPointer work = (UnidbgPointer) buf.share(0x8000);
        config.setLong(0x10, work.peer);

        UnidbgPointer out = (UnidbgPointer) buf.share(0x20000);
        Symbol mdct = module.findSymbolByName("Mdct", false);
        mdct.call(emulator, out, in, config);

        StringBuilder sb = new StringBuilder("DIRECT_MDCT:");
        for (int k = 0; k < 960; k++) sb.append(String.format("%.2f,", out.getFloat(k*4)));
        System.out.println(sb);
    }

    public static void main(String[] args) throws Exception {
        L2hcDirectMdct d = new L2hcDirectMdct(args[0]);
        d.run(args[1]);
        d.emulator.close();
    }
}
