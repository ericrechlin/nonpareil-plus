/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Calls the original archived JAR handler; no recovered Java implementation. */
public class FlagProbe extends sim65 {
 public static void main(String[] args) {
  FlagProbe h=new FlagProbe();h.init_ops();
  System.out.println("dispatch[992]="+h.op_fcn[992]);
  for(int flag=0;flag<=1;flag++)for(int status=0;status<=1;status++) {
   h.flags[7]=(byte)flag;h.s[11]=(byte)status;
   h.new op_0f().execute(992);
   if(h.flags[7]!=0 || h.s[11]!=(status|flag))throw new AssertionError("flag truth table");
   System.out.println("F7="+flag+" S11="+status+" -> F7="+h.flags[7]+" S11="+h.s[11]);
  }
 }
}
