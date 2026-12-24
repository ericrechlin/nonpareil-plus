/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

/** Host JDK test of the Android Time-module continuity policy. */
public final class TimeContinuityTest {
 static int checks;
 static void check(boolean ok,String what){if(!ok)throw new AssertionError(what);checks++;}
 static final long P=11,OTHER=22,DAY=86_400_000L;
 static TimeContinuity.Stamp stamp(long wall,long realtime,int boot,long process,boolean running){
  return new TimeContinuity.Stamp("41cx",wall,realtime,boot,process,running);
 }
 static void near(double a,double b,String what){check(Math.abs(a-b)<1e-9,what+": "+a+" != "+b);}
 public static void main(String[] args){
  long wall=1_800_000_000_000L,rt=5_000_000L;
  // In-process background: elapsedRealtime delta, regardless of the setting.
  TimeContinuity.Decision d=TimeContinuity.decide(stamp(wall,rt,7,P,true),"41cx",wall+300_000,rt+300_000,7,P,false);
  near(d.seconds,300,"background seconds");check(d.source.equals("elapsedRealtime"),"background source");check(!d.capped,"no cap");
  // Same boot, user moved the wall clock back a day or forward a year:
  // the monotonic elapsedRealtime is used, so the wall clock change is ignored.
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall-DAY,rt+120_000,7,P,true);
  near(d.seconds,120,"same boot ignores backwards wall clock");check(d.source.equals("elapsedRealtime"),"same boot source");
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+365*DAY,rt+120_000,7,P,true);
  near(d.seconds,120,"same boot ignores forward wall jump");
  // Time zone changes do not alter currentTimeMillis (UTC), and same-boot time uses elapsedRealtime.
  // After a reboot only the wall clock is available.
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+120_000,1_000,8,P,true);
  near(d.seconds,120,"reboot wall delta");check(d.source.equals("wall-clock"),"reboot source");
  // Unknown boot counter also falls back to the wall clock.
  d=TimeContinuity.decide(stamp(wall,rt,-1,OTHER,true),"41cx",wall+5_000,rt+9_000,-1,P,true);
  near(d.seconds,5,"unknown boot uses wall");check(d.source.equals("wall-clock"),"unknown boot source");
  // elapsedRealtime smaller than the stamp under the same boot id is inconsistent; fall back to wall.
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+2_000,rt-1,7,P,true);
  near(d.seconds,2,"inconsistent realtime falls back to wall");
  // Edge case 1a: the wall clock went backwards across a reboot: nothing is forwarded.
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall-3_600_000,1_000,8,P,true);
  near(d.seconds,0,"negative delta never forwarded");check(d.measuredMs==-3_600_000&&d.reason.contains("negative"),"negative delta logged: "+d);
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall,1_000,8,P,true);
  near(d.seconds,0,"zero delta");
  // Edge case 1b: a single forward jump is capped at 400 days, and the measured value is kept for the log.
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+3650*DAY,1_000,8,P,true);
  near(d.seconds,400*86_400.0,"cap 400 days");check(d.capped&&d.measuredMs==3650*DAY,"cap logged: "+d);
  check(d.toString().contains("capped=true")&&d.toString().contains("measured="+3650*DAY+"ms"),"log line: "+d);
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+400*DAY,1_000,8,P,true);
  near(d.seconds,400*86_400.0,"exactly 400 days");check(!d.capped,"exactly the cap is not capped");
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+30*DAY,1_000,8,P,true);
  near(d.seconds,30*86_400.0,"30-day closure");check(!d.capped,"30 days below cap");
  // Same-boot realtime deltas are capped too.
  d=TimeContinuity.decide(stamp(wall,0,7,P,true),"41cx",wall,401*DAY,7,P,true);
  near(d.seconds,400*86_400.0,"realtime cap");check(d.capped,"realtime capped");
  // Never forward a calculator that was paused when stamped.
  d=TimeContinuity.decide(stamp(wall,rt,7,P,false),"41cx",wall+300_000,rt+300_000,7,P,true);
  near(d.seconds,0,"paused background");check(d.reason.contains("paused"),"paused reason");
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,false),"41cx",wall+300_000,rt+300_000,7,P,true);
  near(d.seconds,0,"paused closure");
  // Closed-app setting off: closure ignored, background still forwarded.
  d=TimeContinuity.decide(stamp(wall,rt,7,OTHER,true),"41cx",wall+120_000,rt+120_000,7,P,false);
  near(d.seconds,0,"setting off closure");check(d.reason.contains("closed"),"setting reason");
  // A stamp for another model is not applied to this one.
  d=TimeContinuity.decide(stamp(wall,rt,7,P,true),"41cv",wall+120_000,rt+120_000,7,P,true);
  near(d.seconds,0,"other model");
  d=TimeContinuity.decide(null,"41cx",wall,rt,7,P,true);
  near(d.seconds,0,"no stamp");
  System.out.println("TimeContinuityTest PASS "+checks+" checks");
 }
}
