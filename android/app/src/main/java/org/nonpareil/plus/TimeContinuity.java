/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

/**
 * Pure policy for keeping an HP-41 Time module/CX clock running while the
 * Activity is in the background or the app is closed, as on real hardware.
 *
 * A stamp is recorded whenever the live calculator is stopped by the
 * lifecycle (onPause), together with the saved state. On the next resume the
 * elapsed host time is computed here and forwarded through np_tick, whose
 * Phineas catch-up is constant time (no per-cycle emulation).
 *
 * Elapsed time source:
 *  - same boot: SystemClock.elapsedRealtime delta. It is monotonic, counts deep
 *    sleep, and ignores user changes to the wall clock or time zone;
 *  - different/unknown boot: System.currentTimeMillis delta, which can be
 *    wrong after a user clock change. A negative wall delta is never applied
 *    and any single forward jump is capped at {@link #MAX_FORWARD_MS}.
 *
 * Never forwarded: a calculator the user (or a debugger stop/breakpoint) had
 * paused when the stamp was taken; a stamp for a different model; and a
 * closed-app interval when "Keep Time module running while closed" is off.
 * Background time within the same process is always forwarded.
 */
final class TimeContinuity {
 /** Largest single forward jump applied (400 days). */
 static final long MAX_FORWARD_MS=400L*24*60*60*1000;

 static final class Stamp {
  final String model;final long wallMs,realtimeMs,processToken;final int boot;final boolean running;
  Stamp(String model,long wallMs,long realtimeMs,int boot,long processToken,boolean running){
   this.model=model;this.wallMs=wallMs;this.realtimeMs=realtimeMs;this.boot=boot;this.processToken=processToken;this.running=running;
  }
 }

 static final class Decision {
  /** Seconds to forward; 0 when nothing is applied. */
  final double seconds;
  /** "elapsedRealtime", "wall-clock" or "none". */
  final String source;
  /** Raw measured delta before clamping, in milliseconds (may be negative). */
  final long measuredMs;
  final boolean capped;
  final String reason;
  Decision(double seconds,String source,long measuredMs,boolean capped,String reason){
   this.seconds=seconds;this.source=source;this.measuredMs=measuredMs;this.capped=capped;this.reason=reason;
  }
  @Override public String toString(){
   return String.format(java.util.Locale.ROOT,"applied=%.3fs source=%s measured=%dms capped=%b reason=%s",seconds,source,measuredMs,capped,reason);
  }
 }

 static Decision none(String reason){return new Decision(0,"none",0,false,reason);}

 /**
  * @param bootNow boot counter now, or -1 when unknown
  * @param keepWhileClosed the "Keep Time module running while closed" setting
  */
 static Decision decide(Stamp s,String model,long wallNow,long realtimeNow,int bootNow,long processNow,boolean keepWhileClosed){
  if(s==null)return none("no stamp");
  if(s.model==null||!s.model.equals(model))return none("stamp is for model "+s.model);
  if(!s.running)return none("calculator was paused");
  boolean sameProcess=s.processToken==processNow;
  if(!sameProcess&&!keepWhileClosed)return none("app was closed and keep-running-while-closed is off");
  long measured;String source;
  if(s.boot>=0&&s.boot==bootNow&&realtimeNow>=s.realtimeMs){
   measured=realtimeNow-s.realtimeMs;source="elapsedRealtime";
  }else{
   measured=wallNow-s.wallMs;source="wall-clock";
  }
  if(measured<=0)return new Decision(0,source,measured,false,measured<0?"negative delta ignored":"no elapsed time");
  boolean capped=measured>MAX_FORWARD_MS;
  long applied=capped?MAX_FORWARD_MS:measured;
  return new Decision(applied/1000.0,source,measured,capped,sameProcess?"background":"closed");
 }

 // SharedPreferences keys; MainActivity owns the Android persistence.
 static final String KEEP="time/keep-running-closed";
 static final String MODEL="time/model",WALL="time/wall",REALTIME="time/realtime",BOOT="time/boot",PROCESS="time/process",RUNNING="time/running";

}
