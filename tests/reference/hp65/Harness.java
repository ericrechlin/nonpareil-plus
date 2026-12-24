/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.io.*;

/* Differential driver subclassing the ORIGINAL sim65.jar class; no
   decompiled source is compiled or incorporated. */
public class Harness extends sim65 {
    static long instructions = 0;
    static final java.util.List<long[]> sched = new java.util.ArrayList<long[]>();

    public java.net.URL getDocumentBase() {
        try { return new File(System.getProperty("hp65.reference.dir", ".")).toURI().toURL(); }
        catch (Exception e) { throw new RuntimeException(e); }
    }
    public String getParameter(String name) { return null; }
    synchronized void update_display(String s) { }
    void my_sleep(long t) { }
    void do_trace(String s) { }
    void display_regs(boolean r) { }

    public static void main(String[] args) throws Exception {
        final Harness h = new Harness();
        final boolean syn = args.length > 2 && args.length > 3 && args[3].equals("syn");
        final long limit = syn ? 3 : (args.length > 0 ? Long.parseLong(args[0]) : 5000);
        final short syn0 = syn ? (short)Integer.parseInt(args[1], 16) : 0;
        final short syn1 = syn ? (short)Integer.parseInt(args[2], 16) : 0;
        h.init_breakpoints();
        h.init_source();
        h.read_listing_file("hp65.zip");
        h.init_ops();
        for (int i = 0; i < 1024; i++) {
            final sim65.Operation orig = h.op_fcn[i];
            h.op_fcn[i] = new sim65.Operation() {
                public void execute(int opcode) {
                    if (instructions >= limit)
                        throw new IllegalStateException("done");
                    if (syn && instructions == 0) {
                        /* Install the synthetic pair during the explicit
                           init call, before the loop's first fetch. The
                           debugger() preamble has already reset pc/rom/group. */
                        /* Patch the pair into every group's rom 0 so the
                           preset start group still fetches our words. */
                        for (int g = 0; g < 9; g++) {
                            h.ucode[g][0][0x40] = syn0;
                            h.ucode[g][0][0x41] = syn1;
                        }
                        h.pc = 0x40; h.rom = 0; h.group = 0; h.del_grp = 0;
                        if (args.length > 4)
                            h.group = Integer.parseInt(args[4], 16);
                    }
                    System.out.println("J " + instructions + " pc="
                            + Integer.toOctalString(h.prev_pc) + " op="
                            + Integer.toOctalString(opcode));
                    for (long[] s : sched) {
                        if (instructions == s[0]) h.pressed_key = (int) s[1];
                        else if (instructions == s[0] + 4000) h.pressed_key = -1;
                    }
                    instructions++;
                    orig.execute(opcode);
                }
            };
        }
        h.dkeys[2].value = true;
        /* Keyed scenario "2 ENTER 3 +" (Java key codes), hold 4000 each. */
        if (!syn && args.length > 1 && args[1].equals("keyed")) {
        sched.add(new long[]{5000, 31});   /* '2' */
        sched.add(new long[]{11000, 17});  /* ENTER */
        sched.add(new long[]{17000, 32});  /* '3' */
        sched.add(new long[]{23000, 25});  /* '+' */
        }
        try {
            h.debugger();
        } catch (IllegalStateException e) {
            System.err.println("ok " + instructions);
        } finally {
            StringBuilder b = new StringBuilder();
            b.append("DUMP a=").append(h.reg_to_string(h.a))
             .append(" b=").append(h.reg_to_string(h.b))
             .append(" c=").append(h.reg_to_string(h.c))
             .append(" d=").append(h.reg_to_string(h.d))
             .append(" e=").append(h.reg_to_string(h.e))
             .append(" f=").append(h.reg_to_string(h.f))
             .append(" m=").append(h.reg_to_string(h.m))
             .append(" p=").append(h.p)
             .append(" carry=").append(h.carry)
             .append(" pc=").append(Integer.toOctalString(h.prev_pc))
             .append(" buffer=").append(h.buffer)
             .append(" memlen=").append(h.memlen)
             .append(" endstate=").append(h.endstate)
             .append("\n");
            b.append("S ");
            for (int i = 0; i < 12; i++) b.append(h.s[i]);
            b.append(" F ");
            for (int i = 0; i < 8; i++) b.append(h.flags[i]);
            b.append("\n");
            b.append("RAM");
            for (int r = 0; r < 16; r++) b.append(" ").append(h.reg_to_string(h.ram[r]));
            b.append("\n");
            b.append("MEM");
            for (int r = 0; r < 103; r++) b.append(",").append(h.memory[r]);
            b.append("\n");
            System.out.println(b);
        }
        if (args.length > 2 && args.length > 3 && args[3].equals("syn"))
            System.out.println("SYN group=" + h.group + " del_grp=" + h.del_grp
                    + " rom=" + h.rom + " del_rom=" + h.del_rom);
    }
}
