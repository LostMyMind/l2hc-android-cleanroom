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

// Search window alignment: construct win_in from time samples x window with various
// alignments, call Huawei Mdct directly, find which matches the real encoder output.
public class L2hcAlign extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf;

    public L2hcAlign(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.align")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x40000, true).getPointer();
    }

    public void run(String timeCsv, String winCsv, String targetCsv) throws Exception {
        String[] tp = Files.readAllLines(Paths.get(timeCsv)).get(0).split(",");
        String[] wp = Files.readAllLines(Paths.get(winCsv)).get(0).split(",");
        String[] tgt = Files.readAllLines(Paths.get(targetCsv)).get(0).split(",");
        float[] time = new float[960]; int tn=0;
        for (String p: tp) if(tn<960) time[tn++]=Float.parseFloat(p);
        float[] win = new float[1920]; int wn=0;
        for (String p: wp) if(wn<1920) win[wn++]=Float.parseFloat(p);
        float[] target = new float[960]; int gn=0;
        for (String p: tgt) if(gn<960) target[gn++]=Float.parseFloat(p);

        UnidbgPointer config = (UnidbgPointer) buf.share(0x4000);
        module.findSymbolByName("InitMDCT", false).call(emulator, config, 960);
        config.setLong(0x10, ((UnidbgPointer)buf.share(0x8000)).peer);
        UnidbgPointer in = (UnidbgPointer) buf.share(0x0000);
        UnidbgPointer out = (UnidbgPointer) buf.share(0x20000);
        Symbol mdct = module.findSymbolByName("Mdct", false);

        // candidate: win_in[off + i] = time[i] * win[wstart + i], for i=0..959
        // search off in 0..960, wstart in 0..960
        double bestC=0; int bestOff=0,bestW=0;
        int[] cand={0,120,240,360,480,600,720,840,960};
        for (int off : cand) {
            for (int wstart : cand) {
                for (int i=0;i<1920;i++) in.setFloat(i*4,0f);
                for (int i=0;i<960;i++) {
                    if (off+i<1920) in.setFloat((off+i)*4, time[i]*win[wstart+i]);
                }
                mdct.call(emulator,out,in,config);
                double c = corr(out,target,960);
                if (c>bestC) { bestC=c; bestOff=off; bestW=wstart; }
            }
        }
        System.out.printf("BEST corr=%.4f off=%d wstart=%d%n", bestC,bestOff,bestW);
    }

    static double corr(UnidbgPointer a, float[] b, int n) {
        double ma=0,mb=0;
        for(int i=0;i<n;i++){ma+=a.getFloat(i*4);mb+=b[i];}
        ma/=n;mb/=n;
        double num=0,da=0,db=0;
        for(int i=0;i<n;i++){double x=a.getFloat(i*4)-ma,y=b[i]-mb;num+=x*y;da+=x*x;db+=y*y;}
        return num/Math.sqrt(da*db+1e-30);
    }

    public static void main(String[] args) throws Exception {
        L2hcAlign d = new L2hcAlign(args[0]);
        d.run(args[1],args[2],args[3]);
        d.emulator.close();
    }
}
