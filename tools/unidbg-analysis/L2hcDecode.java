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
import com.github.unidbg.Symbol;

import java.io.File;
import java.nio.file.Files;
import java.nio.file.Paths;

public class L2hcDecode extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, framePtr, outPcm;

    public L2hcDecode(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.decode")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x20000, true).getPointer();
        framePtr = memory.malloc(0x10000, true).getPointer();
        outPcm = memory.malloc(0x20000, true).getPointer();
    }

    public void decode(String framePath, int rate, int N, int br) throws Exception {
        byte[] frame = Files.readAllBytes(Paths.get(framePath));
        framePtr.write(0, frame, 0, frame.length);

        UnidbgPointer params = (UnidbgPointer) buf.share(0x0000);
        params.setInt(0, rate); params.setShort(4,(short)24); params.setShort(6,(short)2);
        params.setShort(8,(short)N); params.setShort(10,(short)br);

        Symbol gs=module.findSymbolByName("AudioL2hcDecGetSize",false);
        Symbol ini=module.findSymbolByName("AudioL2hcDecInit",false);
        Symbol sp=module.findSymbolByName("AudioL2hcDecSetParam",false);
        Symbol ap=module.findSymbolByName("AudioL2hcDecApply",false);
        UnidbgPointer sizePtr=(UnidbgPointer)buf.share(0x100); gs.call(emulator,sizePtr);
        int sz=sizePtr.getInt(0);
        UnidbgPointer stateBlock=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer stateOut=(UnidbgPointer)buf.share(0x200);
        int ri=ini.call(emulator,stateOut,stateBlock,sz).intValue();
        int rs=sp.call(emulator,stateOut.getLong(0),params).intValue();
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        io.setLong(0,framePtr.peer); io.setInt(8,frame.length);
        io.setLong(0x10,outPcm.peer); io.setInt(0x18,0);
        int rc=ap.call(emulator,stateOut.getLong(0),io).intValue();
        int outBytes=io.getInt(0x18);
        System.out.printf("DEC GetSize=%d Init=%d Set=%d Apply=%d out_bytes=%d%n", sz, ri, rs, rc, outBytes);
        // dump decoded PCM as float (24-bit packed) -> hex and md5
        byte[] pcm = outPcm.getByteArray(0, outBytes);
        StringBuilder hx = new StringBuilder();
        for (int i=0;i<Math.min(24,outBytes);i++) hx.append(String.format("%02x", pcm[i]&0xff));
        System.out.println("PCM_HEX="+hx);
        java.security.MessageDigest md = java.security.MessageDigest.getInstance("MD5");
        byte[] hash = md.digest(pcm);
        StringBuilder m = new StringBuilder();
        for (byte b: hash) m.append(String.format("%02x", b&0xff));
        System.out.println("PCM_MD5="+m);
        // write to file via base64-free: write raw to given output path arg
        if (System.getProperty("out") != null) {
            Files.write(Paths.get(System.getProperty("out")), pcm);
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 2) { System.err.println("usage: L2hcDecode <so> <frame> [rate frame br] -Dout=<pcm>"); System.exit(2); }
        L2hcDecode d = new L2hcDecode(args[0]);
        int rate=args.length>2?Integer.parseInt(args[2]):96000;
        int N=args.length>3?Integer.parseInt(args[3]):960;
        int br=args.length>4?Integer.parseInt(args[4]):320;
        d.decode(args[1], rate, N, br);
        d.emulator.close();
    }
}
