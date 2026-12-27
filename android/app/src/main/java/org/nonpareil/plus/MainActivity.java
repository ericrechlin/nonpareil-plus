/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.os.*;
import android.view.*;
import android.graphics.*;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.res.Configuration;
import android.widget.*;
import java.util.*;
import java.io.*;
import org.json.*;
import java.nio.charset.StandardCharsets;

/** All JNI access is confined to the UI thread, including lifecycle calls. */
public final class MainActivity extends Activity {
 final CalculatorDialogs dialogs=new CalculatorDialogs(this);
 private void closeSessionDialogs(){confirmedCardTarget=0;dialogs.close();closeSettings();}
 private FaceplatePacs faceplatePacs = new FaceplatePacs();
 static { System.loadLibrary("nonpareil_android"); }
 static native long open(String path);
 static native long openRom(String path,String rom);
 static native void close(long h);
 static native int width(long h);
 static native int height(long h);
 static native String openError();
 static native String changeSkin(long h,String path);
 static native int skinTraits(String path);
 static native void audioOpen();
 static native boolean beepSupported(long handle);
 static native void allowBeep(boolean allow);
 static native void render(long h,Bitmap bitmap);
 /** Whether render() would change the frame: the display, an annunciator, a key's look, the card or the paper. Consumes nothing. */
 static native boolean needsDraw(long h);
 static native boolean adaptive(long h);
 static native boolean setRenderSize(long h,int width,int height);
 static native int renderSizeKept(long h,int width,int height);
 static native boolean paintAhead(long h,int width,int height);
 static native boolean paintSoon(long h,int width,int height);
 static native void setOpenPreview(boolean on);
 static native int[] faceIcon(long h,int side);
 static native void setOrientationLock(long h,int lock);
 static native int orientationLock(long h);
 static native boolean magnifyDisplay(long h);
 static native void setMagnifyDisplay(long h,boolean on);
 static native void setMagnifyOrientation(long h,char orientation,boolean on);
 static native char shownOrientation(long h);
 static native boolean hasCompact(long h);
 static native boolean compact(long h);
 static native void setCompact(long h,boolean on);
 static native boolean hasKeymapLabels(long h);
 /** Help > HP documentation: the open calculator's entries from the core
  *  (native/hp_docs.c), one per line: menu, submenu, separator, title, URL, tab-separated. */
 static native String docs(long h);
 static native boolean keymapLabels(long h);
 static native void setKeymapLabels(long h,boolean on);
 static native int visibleFaceOrientation(long h);
 static native int standardOrientation(long h);
 static native boolean twoOrientations(long h);
 /* Keyboard overlays (native/overlay.h), the HP-41's and the Voyagers'; a choice returns null or why it failed. */
 static native boolean overlayAvailable(long h);
 /* The overlay library, files/overlays/overlays.xml (copied from assets/overlays). */
 static native String overlayLibraryOpen(String index);
 static native int overlayCount();
 static native String overlayName(int i);
 static native String overlayGroup(int i);
 static native int overlayGroupCount();
 static native int[] overlayModuleEntries(long h);
 /* The open calculator's overlays only (its keyboard's family, its model). */
 static native boolean overlayFits(long h,int i);
 static native boolean overlayGroupFits(long h,int g);
 static native boolean overlayMenuGrouped(long h);
 static native String overlayGroupName(int g);
 static native int overlayChoice(long h);
 static native String overlayChoose(long h,int index);
 static native String overlayChooseText(long h,byte[] text);
 static native void tick(long h,double seconds);
 static native boolean setSpeed(long h,double ratio);
 static native int capabilities(long h);
 static native String wandTree(long h,String query,boolean superscripts);
 static native boolean wandNumberValid(String data);
 static native String wandSend(long h,String action,String data);
 static final int CAP_WAND=256, PANE_WAND=12, MENU_WAND=122;
 String wandInput="";
 WandPanel wandPanel;
 long wandRefreshLast;
 static final int CAP_HP41=1, CAP_HP41_READER=128;
 boolean hasHp41Reader(){return (capabilities(handle)&CAP_HP41_READER)!=0;}
 private boolean cardLibraryAvailable(){return (capabilities(handle)&(2|CAP_HP41_READER))!=0;}
 static native int firmwareCount(long h);
 static native String firmwareName(long h,int i);
 static native String firmwareLabel(long h,int i);
 static native String firmwareCurrent(long h);
 static native boolean firmwareSelect(long h,String name);
 /* Panamatik: a board runs this calculator; keep every board awake;
    what the boards measure (the battery's voltage and temperature). */
 static native boolean lpPresent(long h);
 static native String activeModel(long h);
 static native void lpKeepAwake(boolean on);
static native int hostClocks(int change);   /* np_hp41/hp75_set_host_clock; bits 0 and 1 are on */
 /** The HP-75C Large Screen's font for every HP-75: change -1 queries; h if not 0 is redrawn. */
 static native int hp75ScreenFont(long h,int change);
 static native String[] hp75ScreenFontNames();
 static native int hp41Font(long h,int change);
 static native String[] hp41FontNames();
 /* The default face shows the keys of the calculator picked on the firmware's menu. */
 static native void lpGuise(boolean on);
 static native boolean lpGuiseUpdate(long h);
 static native void lpHostSensors(double volts,double celsius);
 static native void pointer(long h,int x,int y,boolean down);
 static native void key(long h,int code,boolean down);
 static native boolean rollover(long h);
 static native boolean controlAt(long h,int x,int y);
 static native byte[] displayValue(long h);
 static native boolean pointOnKey(long h,int x,int y);
 static native boolean hostKeyMapped(long h,int key);
 static native String pauseNoticeText();
 static native int pauseNoticeMs();
 static native String[] modulePorts(long h);
 static native String[] moduleChoices(long h,int port,String directory,String recents);
 /* The HP-41 Modules Browser (native/hp41_module_browser.h). */
 static native String moduleRecentsAdd(String list,String file);
 static native String[] moduleCatalog();
 static native boolean moduleBrowserShows(int row,int filter,String search);
 static native String moduleDetails(int row);
 static native String moduleLabel(String path);
 static native String moduleInstall(long h,String path,int port);
 /** A .ROM image converted to a module file in dir (hint 0 infer, 1 separate pages, 2 banks):
  *  {"1", path}, {"2", question, pages answer, banks answer} or {"0", why}. */
 static native String[] romConvert(String path,String name,String dir,int hint);
 static native String moduleMoveTo(long h,int from,int to);
 static native String[] cardRead41(long h,String path);
 static native int programsRead(long h);
 static native String cardWarning41(long h);
 /* 0.16 module memory (doc/native/hp41-module-memory.md). */
 static native String[] moduleChangePreview(long h,int op,int port,int to,String path);
 static native String moduleRemoveChecked(long h,int port);
 static native String stateNotice();
 /* Program listings (native/program_loader.h; doc/native/program-loader.md). */
 static native String programLoad(long h,String text,boolean clear);
 static native int programStatus();
 static native String programReadback();
 /* Program Memory (native/program_memory.h). */
 static native boolean progmemSupported(long h);
 static native boolean progmemReadOnly(long h);
 static native String[] progmemCatalog(long h);
 static native String progmemRead(long h);
 static native int progmemStatus();
 static native String progmemExportText(long h,int index,String rows);
 static native long newProgramEditor();
 static native void closeProgramEditor(long editor);
 static native String programEditor(long editor,long h,String command,int row,String value);
 static native String progmemMessage();
 static native String progmemHp55ShiftLabel(String codes,String previous);
 /* Back labels from the core (native/back_label.h, back_diagram.c), as on Win32. */
 static native boolean backDiagramAvailable(String model);
 static native int[] backDiagram(String model);
 static native String backLabel(long handle);
 /* The back is vector, painted at the size it is shown:
    the label's design size {w,h}, and a window of it at any scale. */
 static native int[] backDesignSize(String model);
 static native int[] backView(String model,double scale,int x,int y,int width,int height);
 /* A Voyager's back label has its regions stacked into a
    portrait label for a tall view; this maps a model id to the one to show. */
 static native String backOrient(String model,boolean portrait);
 /** HP-41 Modules view (13 parity with Win32). */
 final HP41Modules modules=new HP41Modules(this);
 static native void pointerId(long h,int id,int x,int y,boolean down);
 static native boolean powerSwitchAt(long h,int x,int y);
 static native void pointerMove(long h,int id,int x,int y);
 static native boolean pointerHold(long h,int id);
 static native void releaseInput(long h);
 static native void keyIdentity(long h,int source,int key,boolean down);
 private static native int hp75KeyRoom(long h);
 /** When the next press was made (its event's time, ms); 0: not known. */
 static native void inputTime(long h,long ms);
 static native void pause(long h,boolean paused);
 static native boolean timeModule(long h);
 static native boolean clocksActivated(long h);   /* np_clocks_activated: the clock from the computer */
 static native byte[] displayText(long h);
 static native void reset(long h);
 static native String beginPaste(long h,byte[] utf8,long now);
 static native String pasteFrame(long h,long now);
 static native void cancelPaste(long h);
 static native boolean factoryReset(long h,String path);
 static native boolean state(long h,String path,boolean save);
 static native boolean hpilConnect(long h,String peer,int outgoing,int incoming);
 static native void hpilDisconnect(long h);
 static native String hpilStatus(long h);
 static native int hpilAutoIdy(long h,int change);
 static native boolean lod(long h,String path,boolean save);
 static native boolean dump(long h,String path,boolean save);
 /** A key was pressed or something was changed since the calculator opened. */
 static native boolean used(long h);
 /** The same since setSaved. */
 static native boolean changed(long h);
 static native void setSaved(long h);
 static native String[] programNames(long h);
 static native boolean exportProgram(long h,String path,int index);
 static native boolean program(long h,String path,boolean save);
 static native String userRegisters(long h);
 /** Set on Stack and registers ("" or why not), the writable records, clipboard text. */
 static native String registerSet(long h,char kind,String label,String text);
 static native String flagTable(long h);
 static native String registerWritable(long h);
 static native String registerClipboard(long h);
 static native String nutRamText(long h);
 static native String nutRamSet(long h,int address,String text);
 static native String nutRamSetWords(long h,int block,int address,String text);
 static native String inspect(long h,boolean memory);
 static native String[] moduleNames(long h);
 static native String moduleInfo(long h,boolean full);
 static native int printerMode(long h,int change);
 /** The HP-75C Large Screen: grid 0 (the face's) to 5, key hints 0/1; -1 query or none. */
 static native int hp75ScreenGrid(long h,int change);
 /** The HP-75C's HP-IL devices for the HP-75 h (when it is one) and every one opened after (native/hp75_hpil.h). */
 static native void hp75HpilSet(long h,int devices,int readOnly,String disc1,String disc2,String dosIn,String dosOut);
 static native String[] hp75Media();
 static native String hp75NewImage(String path,int medium);
 static native String hp75CheckImage(String path);
 static native long hp75DiscStamp(long h,int drive);
 /** Load Program (native/hp75_load.h): what the file at path holds, as native/android.c describes, and the load of the files chosen ("1"/"0" each). */
 static native String hp75LoadRead(long h,String path);
 static native String hp75Load(long h,String chosen);
 static native void hp75DoslinkClear(long h);
 static native boolean hp75DoslinkError(long h);
 static native int hp75KeyHints(long h,int change);
 static native String[] hp75Modules(long h);
 static native String hp75Port(long h,int port);
 static native String hp75PortSet(long h,int port,String file);
 static native int hp75Ram(long h);
 static native String hp75RamSet(long h,boolean in);
 static native int hp75Pod(long h);
 static native String hp75PodSet(long h,int kb);
 static native String memoryAction(long h,int action,int address,long value,String text);
 static native boolean moduleRemove(long h,int port);
 static native boolean moduleMove(long h,int port,int delta);
 static native boolean hp41New(long h,boolean removeModules);
 static native String lodError();
 static native boolean module(long h,String path);
 static native String moduleLoadChecked(long h,String path);
 static native boolean card(long h,String path,int action);
 static native String cardEraseWarning(long h,String path);
 void confirmCard(String path,Runnable insert){
  confirmCard("Blank card",cardEraseWarning(handle,path),"65".equals(model)?"Erase program":"Erase steps",insert);
 }
 private void confirmCard(String title,String warning,String action,Runnable insert){
  if(warning==null){insert.run();return;}
  AlertDialog dialog=dialogs.builder().setTitle(title).setMessage(warning)
   .setPositiveButton(action,(d,w)->insert.run()).setNegativeButton("Cancel",null).show();
  Button cancel=dialog.getButton(AlertDialog.BUTTON_NEGATIVE);
  cancel.setFocusableInTouchMode(true);
  cancel.requestFocus();
 }
 void cardChanged(){
  programMemory.cardChanged();
  if(wandPanel!=null)wandPanel.refresh();
  refreshStack();
  refreshNutRam();
  if(page==PANE_DEBUGGER||page==PANE_PROGRAM_DEBUGGER||sidePaneShowing(PANE_DEBUGGER)||sidePaneShowing(PANE_PROGRAM_DEBUGGER))
   refreshDebugger();
  if(view!=null)view.invalidate();
 }
 private void insertCard(String path,int action){
  if(card(handle,path,action)){cardLibrary.clearActive(model);cardChanged();}
  else message(action==0?"Cannot insert this card: invalid format or reader busy. The transaction may have changed calculator state.":"Card reader unavailable or busy.");
 }
 static native String[][] registerSnapshot(long h);
 static native String registerApply(long h,String generation,int[] rows,String[] values);
 RegisterEditor registerEditor;
 long registerHandle(){return handle;}
 String currentModel(){return model;}
 String toolModel(){return lpPresent(handle)?activeModel(handle):model;}

 // Program Library (native/program_library.h): open a filesystem copy of
 // assets/programs/library.xml; JSON of the listings that fit calculator h;
 // load entry index (clear = CLEAR PRGM first), status via programStatus.
 static native long programLibraryOpen(String path);
 static native void programLibraryClose(long library);
 static native String programLibraryJson(long h,long library,boolean every);
 static native String programLibraryLoad(long h,long library,int index,boolean clear);
 static native String programLibraryPreview(long h,long library,int index);
 static native String programLibraryDuplicates(long h,long library,int index);
 static native String programLibraryLoadDup(long h,long library,int index,boolean replace);
 static native long libraryOpen(String path);
 static native void libraryClose(long h);
 static native byte[][] libraryEntries(long h);
 // The name to show per entry ("BD1-04A", "BD1-04A-2"), in libraryEntries order.
 static native String[] libraryNames(long h);
 static native String libraryPacLabel(long h,int index,String model);
 static native boolean libraryLoad(long h,long library,int index);
 static native boolean libraryShow(long h,long library,int index);
 static native String libraryMessage();
 static native long libraryHp41Environment(long h);
 static native String libraryHp41Reader(long h);
 static native String libraryTranslation(long h,long library,int index,boolean bundled);
 static native boolean libraryTranslate(long h,long library,int index,boolean bundled,String ticket);
 static native boolean libraryIsProgram(long library,int index);
 static native long libraryStartHp41(long h,long library,int index);
 static native String libraryFinishHp41(long job);
 static native String libraryHp41Offer(long h,long library,int index,boolean bundled,String proof);
 static native boolean libraryHp41Load(long h,long library,int index,boolean bundled,String proof,String ticket);
 static native String hp41DataTrack(long h,String path,boolean write);
 static native boolean libraryLabels(long library,int index,byte[][] labels);
 static native boolean libraryWrite(long library,String path);
 private CardLibrary cardLibrary;
 void cardMessage(String text){message(text);}
 boolean loadLibraryCard(long library,int index,String target){
  boolean wasPaused=!running(handle);
  if(!model.equals(target)&&!select(target))return false;
  if(wasPaused)pause(handle,true);
  boolean ok=libraryLoad(handle,library,index);
  paused=!running(handle);if(paused||!resumed)pause(handle,true);tickLast=System.nanoTime();
  if(!ok||hasHp41Reader())message(libraryMessage());
  if(ok)cardChanged();
  return ok;
 }
 boolean loadTranslatedLibraryCard(long library,int index,boolean bundled,String ticket){
  boolean ok=libraryTranslate(handle,library,index,bundled,ticket);
  paused=!running(handle);if(paused||!resumed)pause(handle,true);tickLast=System.nanoTime();
  message(libraryMessage());
  if(ok)cardChanged();
  return ok;
 }
 /** Show the selected card in the card window without reading it. */
 boolean showLibraryCard(long library,int index,String target){
  if(!model.equals(target)&&!select(target))return false;
  boolean ok=libraryShow(handle,library,index);
  message(libraryMessage());
  if(ok){cardText=false;refreshCardLabels();}
  return ok;
 }
 void refreshCardLabels(){if(view!=null)view.invalidate();}
 static native boolean libraryCapture(long h,String manifest,String data,String temporary,byte[] title,boolean hp65);
 void captureLibraryCard(){
  if(!model.equals("65")&&!model.equals("67")&&!model.equals("97")){message("Select HP-65, HP-67 or HP-97 to capture a returned card.");return;}
  EditText title=new EditText(this);title.setHint("Card title");title.setText(cardLibrary.prefs.getString("capture-title",""));
  title.addTextChangedListener(new android.text.TextWatcher(){
   public void beforeTextChanged(CharSequence s,int start,int count,int after){}
   public void onTextChanged(CharSequence s,int start,int before,int count){cardLibrary.prefs.edit().putString("capture-title",s.toString()).commit();}
   public void afterTextChanged(android.text.Editable text){}
  });
  dialogs.builder().setTitle("Capture returned program card").setMessage("Captures the returned card snapshot. To record a newly entered program, first write it to a blank card in W/PRGM mode.").setView(title)
   .setPositiveButton("Capture",(d,w)->{
    File dir=new File(getFilesDir(),"pacs/user-created");if(!dir.isDirectory()&&!dir.mkdirs()){message("Cannot create user library.");return;}
    String name=UUID.randomUUID().toString().replace("-","").substring(0,16)+(model.equals("65")?".prog":".xml");
    if(libraryCapture(handle,new File(dir,"labels.xml").getPath(),new File(dir,name).getPath(),new File(dir,"manifest-"+UUID.randomUUID()+".tmp").getPath(),title.getText().toString().getBytes(java.nio.charset.StandardCharsets.UTF_8),model.equals("65"))){
     cardLibrary.prefs.edit().remove("capture-title").commit();
     try{cardLibrary.read();message("Card captured in user-created library.");}catch(IOException ex){message(ex.toString());}
    }else message("Cannot capture card. Check that a completed card is available and the title uses 1–79 UTF-8 bytes. Existing cards are preserved.");
   }).setNegativeButton("Cancel",null).show();
 }

/* The tape as dots, 168 a row (0xff000000 ink on 0xffffffff paper): an empty
   array when nothing has printed, else the roll - its blank lead line,
   then each line's slot of two feed rows above its
   eight dot rows, ten rows a line - as the face's paper and the exports
   show it. */
static native int[] paper(long h);
private static native boolean scalePaper(int[] dots,int first,Bitmap output);
 static native void clearPaper(long h);
 private static native boolean paperFile(long h,String path,boolean save);
 /** The tape as plain text (doc/native/printer-text.md), LF line ends; null without paper. */
 static native String paperPlainText(long h);
 static native boolean printedPaperAt(long h,int x,int y);
 static native int[] paperRect(long h);
 static native int paperRevision(long h);
 static native int[] paperDots(long h);
/* The tape decoded to text cells for the HP printer font
   (assets/HPprinter.ttf), as Win32's "HP printer font (smooth)" paper style
   draws it: {kind, lines, per line the cell count or -1 when not text,
   then column, glyph, ROM-dot-count triples}. Null when this printer
   decodes to no text. */
static native int[] paperText(long h);
/* The ink and the HP printer font of the paper the core draws itself,
   on a face whose printhead moves (paperRect is null there). */
static native void paperStyle(long h,boolean blue,boolean font);
/** The HP printer font for that paper, called back from render()
 *  (native/android.c android_paper_font): ink coverage, a byte a pixel, of the
 *  tape's lines first to first+lines-1 at samples pixels a dot, transparent
 *  where the font draws nothing; null when nothing decodes. */
static byte[] paperFontBand(long h,int first,int lines,int samples){
 int width=PaperCells.WIDTH*samples,full=lines*10*samples;
 Bitmap layer=PaperFont.band(null,paperText(h),width,full,samples,samples,(first+1)*10,PaperFont.samples(width,full));
 if(layer==null)return null;
 int stride=layer.getRowBytes();
 java.nio.ByteBuffer pixels=java.nio.ByteBuffer.allocate(stride*full);
 layer.copyPixelsToBuffer(pixels);layer.recycle();
 byte[] cover=new byte[width*full],rows=pixels.array();
 for(int y=0;y<full;y++)System.arraycopy(rows,y*stride,cover,y*width,width);
 return cover;
}
/* The design size of the face the current orientation
   shows (the locked face when an orientation lock is set), for keeping the
   default proportions. */
static native int[] designSize(long h,int width,int height);   // the face a view of this size shows
/* The face's rectangle {x, y, w, h, 'L' | 'P'} in a raster of that
   size, as np_set_render_size would lay it out (native/face.c np_face_rect); null for a
   bitmap skin or a refused size. The view maps the rectangle of a raster it holds onto the
   one the area takes now, and lays the face out again only when that would change it. */
static native int[] faceRect(long h,int width,int height);
 private long handle;
 private String model="15c";
 static native boolean thermalConnect(long h,String peer,int port);
 static native void thermalDisconnect(long h);
 static native String thermalStatus(long h);
 static native boolean infraredConnect(long h,String peer,int port);
 static native void infraredDisconnect(long h);
 static native String infraredStatus(long h);
 static native int[] cardBandGeometry(long h);
 static native String libraryDataPath(long library,int index);
 static native float[] cardOutline(float width,float height,boolean hp65,int clipped);
 static native int cardYellow();
 static native int cardStock();
 static native long cardDrawnLoad(long handle,String cardPath);
 static native boolean cardWritable(long handle);
 static native long cardRevision(long handle);
 static native String[] cardSlot(long handle);
 static native boolean cardLetter(long handle,byte[][] fields);
 static native void cardDrawnFree(long drawn);
 static native int[] cardDrawnPicture(long drawn,int width,int height,boolean handheld,double keyA,double keyE,float tl,float tr,float br,float bl,float[] contour);
 static native int[] cardDrawnPaint(long drawn,int width,int height,int background);
 /** The active card's drawing, loaded once per card; replaced or freed on card change or eject. */
 private CardArt cardArt;
 /** A tap switches the active card to text until it is toggled or replaced. */
 boolean cardText=false;
 private String[] insertedCard;
 private long insertedRevision,insertedHandle;
 void syncInsertedCard(){
  long revision=cardRevision(handle);
  if(handle==insertedHandle && revision==insertedRevision)return;
  releaseCardArt();
  insertedHandle=handle;insertedRevision=revision;
  insertedCard=revision==0?null:cardSlot(handle);
  if(insertedCard==null)return;
  CardLibrary.Entry entry=cardLibrary==null?null:cardLibrary.match(insertedCard);
  String path=entry==null?null:libraryDataPath(entry.collection.handle,entry.index);
  cardArt=CardArt.load(handle,Long.toString(revision),path);
  cardText=false;
 }
 void releaseCardArt(){if(cardArt!=null)cardArt.close();cardArt=null;insertedHandle=0;insertedRevision=0;insertedCard=null;}
 static String editableCardLabel(String text){
  return text.contains("\n")?text:text.replace("; f:","\nf:");
 }
 static void cardLineHint(LinearLayout form,String model){
  TextView hint=new TextView(form.getContext());
  hint.setText("A–E labels allow "+("65".equals(model)?3:2)+" lines each. Press Enter for a new line.");
  form.addView(hint);
 }
 void labelInsertedCard(){
  syncInsertedCard();
  if(insertedCard==null)return;
  LinearLayout fields=new LinearLayout(this);fields.setOrientation(LinearLayout.VERTICAL);
  cardLineHint(fields,model);
  EditText[] edits=new EditText[6];
  for(int i=0;i<6;i++){
   String label=i==0?"Title":Character.toString((char)('A'+i-1));
   EditText input=new EditText(this);edits[i]=input;input.setSingleLine(i==0);
   if(i>0)input.setMinLines(2);
   input.setHint(label);input.setContentDescription(label);input.setText(i==0?insertedCard[0]:editableCardLabel(insertedCard[i+1]));fields.addView(input);
  }
  ScrollView scroll=new ScrollView(this);scroll.addView(fields);
  AlertDialog dialog=dialogs.builder().setTitle("Label card").setView(scroll)
   .setNegativeButton("Cancel",null).setPositiveButton("Save",null).create();
  dialog.setOnShowListener(x->dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
   if(!dialogs.current(dialog))return;
   byte[][] values=new byte[6][];
   for(int i=0;i<6;i++)values[i]=edits[i].getText().toString().getBytes(StandardCharsets.UTF_8);
   if(cardLetter(handle,values)){refreshCardLabels();dialog.dismiss();}
   else message("Check each label’s line limit. Use at most 79 UTF-8 bytes for the title and 39 for each key.");
  }));dialog.show();
 }
 static native byte[][] cardBandFit(byte[] name,byte[] id,double x,double y,double w,double h,int desired);
 static double[] cardBandMeasure(byte[] utf8,int size){return CardBand.measure(utf8,size);}
 static native int[] displayRect(long h);
 static native boolean debugWriteRam(long handle,int address,String value);
 static native int debugResolve(long handle,String value);
 static native String debugWatch(long handle,String value);
 private boolean programListingVisible;
 static native void debugHideProgram(long handle);
 static native int debugStopEvent(long handle);
 private long stopHandle;
 private int previousDebugStop;
 static native boolean debugProgramSupported(long handle);
 static native String debugViewText(long handle,boolean program,int kind,int scope,int selected,boolean hasRows);
 static native boolean debugAction(long handle,boolean program,int action,int scope,int address);
 void debuggerExecuted(){paused=!running(handle);if(view!=null)view.invalidate();}
 static native String disassembly(long h);
 static native void stepInstruction(long h);
 static native int stepInstructions(long h,int count);
 static native boolean traceFiltered(long h,String path,boolean append,int flags,int bank,int first,int last);
 static native boolean traceStart(long h,String path,boolean append,int flags);
 static native String traceStop(long h);
 static native boolean running(long h);
 /** No key is down, latched or waiting to be typed, the paper button is up and no switch is being slid. */
 static native boolean inputsIdle(long h);
 static native boolean stateHeld(long h,String path);
 /** The firmware a state file names, such as "15c" or "15c-192"; null when it is no state file. */
 static native String stateFirmware(String path);
 static native boolean breakpoint(long h,int address,boolean set);
 static native boolean breakpointText(long h,String text);
 static native String[] breakpointList(long h);
 static native void breakpointAction(long h,int index,boolean remove);
 static native boolean breakpointsEnabled(long h,int change);
 static native String programImport(long h,String path);
 static native boolean skinPreflight(String path,StringBuilder model,StringBuilder error);
 static native String[] dialectNames(long h);
 static native boolean[] dialectSupported(long h);
 static native void setDialect(long h,int dialect);
 private Calculator view;
 private boolean paused;
 private String[] models;
 private String skin;
 private ToolPager pager;
 private LinearLayout split;private View splitterBar;
 private int page;
 /** The pager's debugger page and the side pane's Debugger tool, one DebugScreen per surface. */
 private DebugScreen debugScreen,debugPaneScreen;
 private int dialectIndex;
 private boolean hasBack;private View backView,debugView;
 private BackZoomView pagerBackZoom;
 private FrameLayout toolPage;
 private PrinterPane pagerPrinter;
 private long tickLast,debugRefreshLast;
 private boolean resumed;
 private boolean pasteActive;
 /** Identifies this process: a stamp from another process means the app was closed. */
 static final long PROCESS_TOKEN=new java.security.SecureRandom().nextLong();
 /** Last Time-continuity decision and its cost, for logs and acceptance tests. */
 String lastContinuity;long lastContinuityNanos=-1;
 /** Last text placed on the clipboard by Copy display, and the number of
     copies made (for acceptance tests). */
 String lastCopiedDisplay;int copyCount;
 /* As on Win32 (native/win32_ctrl_copy.h, np_cc_chord):
    Ctrl alone no longer copies. With a keyboard, on C's first key-down:
      Ctrl+C        Copy display as value (the text when it holds no value),
      Ctrl+Shift+C  Copy display as text,
      Ctrl+Alt+C    Copy display as image (the left Alt: AltGr is the right
                    Alt and types characters on many layouts).
    C's auto-repeat, AltGr, the Meta key and Shift+Alt together copy nothing.
    While the calculator has focus no Ctrl chord reaches it or the framework. */
 static boolean isCtrl(int code){return code==KeyEvent.KEYCODE_CTRL_LEFT||code==KeyEvent.KEYCODE_CTRL_RIGHT;}
 /** 0 none, 1 text, 2 value, 3 image (np_cc_action). */
 static int copyChord(KeyEvent e){
  int meta=e.getMetaState();
  if(e.getKeyCode()!=KeyEvent.KEYCODE_C||e.getAction()!=KeyEvent.ACTION_DOWN||e.getRepeatCount()!=0||!e.isCtrlPressed())return 0;
  if((meta&(KeyEvent.META_META_ON|KeyEvent.META_ALT_RIGHT_ON))!=0)return 0;
  boolean shift=(meta&KeyEvent.META_SHIFT_ON)!=0,alt=(meta&KeyEvent.META_ALT_LEFT_ON)!=0;
  if(shift&&alt)return 0;
  return shift?1:alt?3:2;
 }
 @Override public boolean dispatchKeyEvent(KeyEvent e){
  quiet.input(System.nanoTime());
  if(pager!=null&&pager.animation!=null)pager.finishSlide();
  int code=e.getKeyCode(),action=e.getAction();
  if(pasteActive&&action==KeyEvent.ACTION_DOWN&&!isCtrl(code)){
   finishPaste(true);
   if(code==KeyEvent.KEYCODE_ESCAPE)return true;
  }
  if(code==KeyEvent.KEYCODE_MENU&&drawer!=null&&handle!=0){
   if(action==KeyEvent.ACTION_UP){if(drawer.shown())drawer.close();else drawer.show();}
   return true;
  }
  boolean calculator=handle!=0&&view!=null&&getCurrentFocus()==view;
  if(isCtrl(code)){
   // The HP-75C's CTL: Ctrl on its own (doc/native/hp75.md). Not while pasting: an input
   // method can deliver the Ctrl of Ctrl+V after the V, and a key press ends the paste.
   if(calculator&&hostKeyMapped(handle,0x1301)){
    if(action==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0&&!pasteActive)view.hostDown(e,0x10000+code,0x1301);
    else if(action==KeyEvent.ACTION_UP)view.hostUp(0x10000+code);
   }
   return calculator||super.dispatchKeyEvent(e);
  }
  if(calculator&&e.isCtrlPressed()&&!e.isAltPressed()&&!e.isMetaPressed()&&!e.isShiftPressed()){
   // The HP-75C's Emu75 chords (Ctrl+E, F, R, T, Enter, Backspace, Delete):
   // sent only when the model maps them (doc/native/hp75.md).
   int chord=code==KeyEvent.KEYCODE_DEL?0x110a:code==KeyEvent.KEYCODE_FORWARD_DEL?0x110b:
    code==KeyEvent.KEYCODE_ENTER?10:code>=KeyEvent.KEYCODE_A&&code<=KeyEvent.KEYCODE_Z?code-KeyEvent.KEYCODE_A+1:0;
   if(chord!=0&&hostKeyMapped(handle,chord)){
    if(action==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0)view.hostDown(e,0x20000+code,chord);
    else if(action==KeyEvent.ACTION_UP)view.hostUp(0x20000+code);
    return true;
   }
  }
  if(calculator&&e.isCtrlPressed()){
   // Ctrl chords neither reach the calculator nor run framework defaults
   // (Ctrl+Tab would otherwise move focus off the calculator).
   if(code==KeyEvent.KEYCODE_V&&action==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0&&
      !e.isAltPressed()&&!e.isShiftPressed()&&!e.isMetaPressed()){
    if(registerEditor!=null&&registerEditor.dirty())registerEditor.resolve("pasting into the calculator",this::pasteFromClipboard);
    else pasteFromClipboard();
    return true;
   }
   int chord=copyChord(e);
   if(chord==1)copyDisplay();else if(chord==2)copyDisplayValue();else if(chord==3)copyDisplayImage();
   return true;
  }
  return super.dispatchKeyEvent(e);
 }
 /** What the last copy put on the clipboard ("text", "value", "image"), for tests. */
 String lastCopyKind;
 /** Copy display as text: the decoded display text, exactly as Win32 copies it. */
 void copyDisplay(){
  if(handle==0)return;
  byte[] raw=displayText(handle);
  String text=new String(raw==null?new byte[0]:raw,java.nio.charset.StandardCharsets.UTF_8);
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
  if(clipboard==null){message("Clipboard unavailable.");return;}
  clipboard.setPrimaryClip(android.content.ClipData.newPlainText("Calculator display",text));
  lastCopiedDisplay=text;copyCount++;lastCopyKind="text";
  // Android 13+ shows its own copy confirmation.
  if(Build.VERSION.SDK_INT<33)android.widget.Toast.makeText(this,"Display copied: "+text.trim(),android.widget.Toast.LENGTH_SHORT).show();
 }
 /** Copy display as value (np_display_value), or the text when the display
  *  holds no value, as Win32's Ctrl+C does. */
 String lastCopiedValue;
 void copyDisplayValue(){
  if(handle==0)return;
  byte[] raw=displayValue(handle);
  if(raw==null){copyDisplay();return;}
  String value=new String(raw,java.nio.charset.StandardCharsets.UTF_8);
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
  if(clipboard==null){message("Clipboard unavailable.");return;}
  clipboard.setPrimaryClip(android.content.ClipData.newPlainText("Calculator value",value));
  lastCopiedValue=value;copyCount++;lastCopyKind="value";
  if(Build.VERSION.SDK_INT<33)android.widget.Toast.makeText(this,"Value copied: "+value,android.widget.Toast.LENGTH_SHORT).show();
 }
 /** Copy display as image: the display area of the face as it is drawn now,
  *  as a PNG (ClipboardImageProvider serves it to the app that pastes). */
 void copyDisplayImage(){
  if(handle==0||view==null)return;
  Bitmap face=view.bitmap;int[] r=displayRect(handle);
  if(face==null||r==null||r.length!=4||r[2]<=0||r[3]<=0){message("The display cannot be copied as an image.");return;}
  int x=Math.max(0,r[0]),y=Math.max(0,r[1]),w=Math.min(r[2],face.getWidth()-x),hh=Math.min(r[3],face.getHeight()-y);
  if(w<=0||hh<=0){message("The display cannot be copied as an image.");return;}
  File png=ClipboardImageProvider.file(this);
  try{
   File dir=png.getParentFile();if(!dir.isDirectory()&&!dir.mkdirs())throw new IOException("Cannot create "+dir);
   Bitmap crop=Bitmap.createBitmap(face,x,y,w,hh);
   try(OutputStream out=new FileOutputStream(png)){if(!crop.compress(Bitmap.CompressFormat.PNG,100,out))throw new IOException("PNG encoding failed");}
   crop.recycle();
  }catch(IOException ex){message("The display cannot be copied as an image: "+ex.getMessage());return;}
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
  if(clipboard==null){message("Clipboard unavailable.");return;}
  clipboard.setPrimaryClip(android.content.ClipData.newUri(getContentResolver(),"Calculator display image",ClipboardImageProvider.URI));
  copyCount++;lastCopyKind="image";
  if(Build.VERSION.SDK_INT<33)android.widget.Toast.makeText(this,"Display image copied",android.widget.Toast.LENGTH_SHORT).show();
 }
 private void pasteFromClipboard(){
  if(handle==0||paused||!running(handle)){
   message("Resume the calculator before pasting.");
   return;
  }
  finishPaste(false);
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
  android.content.ClipData clip=clipboard==null?null:clipboard.getPrimaryClip();
  if(clip!=null&&clip.getItemCount()>1){
   message("Copy a single piece of text before pasting.");
   return;
  }
  CharSequence text=clip==null||clip.getItemCount()==0?null:clip.getItemAt(0).getText();
  if(text==null||text.length()==0){
   message("The clipboard does not contain text.");
   return;
  }
  if(text.length()>4096){
   message("Copy a shorter number or line of text before pasting.");
   return;
  }
  String error=beginPaste(handle,text.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8),
                         android.os.SystemClock.elapsedRealtime());
  if(error!=null){message(error);return;}
  pasteActive=true;
  android.widget.Toast.makeText(this,"Pasting into calculator",android.widget.Toast.LENGTH_SHORT).show();
 }
 private void finishPaste(boolean announce){
  if(!pasteActive)return;
  cancelPaste(handle);
  pasteActive=false;
  if(announce)android.widget.Toast.makeText(this,"Paste cancelled. Any input already entered remains.",
     android.widget.Toast.LENGTH_SHORT).show();
 }
 private String previousToolModel="";
 private void refreshActiveModel(){
  if(!lpPresent(handle)){previousToolModel=model;return;}
  String runningModel=activeModel(handle);
  if(runningModel.equals(previousToolModel))return;
  String earlier=previousToolModel;
  previousToolModel=runningModel;
  Bundle draft=programMemory.saveDraft();
  boolean registers=registerEditor!=null&&showing(registerEditor.dialog);
  boolean memoryDialog=programMemory.modelChanged();
  boolean libraryDialog=programLibrary.modelChanged();
  dialogs.boardChanged(earlier);
  closeSettings();
  invalidateOptionsMenu();
  if(sidePaneShowing(PANE_PROGRAMS))sidePane.refresh();
  else if(sidePane!=null)sidePane.refreshTabs();
  if(page==PANE_PROGRAMS){
   toolPage.removeAllViews();
   showPage(page);
  }else if(page!=0&&pageTool(page)==null)showPage(0);
  if(registers)registerEditor.show();
  else if(registerEditor!=null&&registerEditor.dirty())registerEditor.refresh();
  if(libraryDialog&&(capabilities(handle)&512)!=0)programLibrary.show();
  if(draft!=null)programMemory.holdDraft(draft,earlier);
  else if(memoryDialog&&progmemSupported(handle))programMemory.show();
  refreshDebugger();
  refreshStack();
 }
 private static final Object ASSET_COPY_LOCK=new Object();
 /** Tests only: draw at every display frame, as the app did before it drew only what changed. */
 static volatile boolean drawContinuously;
 /** Display frames the simulation ran in, and faces drawn (counted by the tests that measure the saving). */
 static volatile int framesRun,framesDrawn;
 /** Tests only: check every frame that is not drawn against what drawing it would show (Calculator.audit). */
 static volatile boolean auditDraw;
 static volatile int auditChecks,auditMisses,auditCovered,auditMissFrames,wantedByCore,wantedBySignature;
 static volatile Bitmap auditMissShown,auditMissNow;
 static volatile boolean auditForget;static volatile int auditBaselines;
 static volatile String auditFirstMiss="";
 /* tests only: the last frames' events, newest last: F frame, C core asked, S fingerprint asked, D real draw, A audit compare (=same, !differs) */
 static final String[] auditTrace=new String[24];static int auditTraceAt;
 static void trace(String e){if(auditDraw){synchronized(auditTrace){auditTrace[auditTraceAt++%auditTrace.length]=e;}}}
 static String traceText(){synchronized(auditTrace){StringBuilder b=new StringBuilder();for(int i=0;i<auditTrace.length;i++){String e=auditTrace[(auditTraceAt+i)%auditTrace.length];if(e!=null)b.append(e).append(' ');}return b.toString();}}
 private final android.view.Choreographer.FrameCallback frameCallback=new android.view.Choreographer.FrameCallback(){
  @Override public void doFrame(long time){
   if(handle==0||view==null)return;
   long now=System.nanoTime();
   if(view.active){
    tick(handle,(now-tickLast)/1e9);
    if(hp75DoslinkError(handle))
     message("DOSLINK could not write the complete output file. Check free space, use Clear pointer and send again.");
    lpGuiseUpdate(handle);   /* the board's calculator changed: the face is laid out again */
    refreshActiveModel();
    view.drainVirtual();
    if(pasteActive){
     String result=pasteFrame(handle,android.os.SystemClock.elapsedRealtime());
     if(result!=null){
      pasteActive=false;
      if(!result.isEmpty())android.widget.Toast.makeText(MainActivity.this,
       "Paste stopped: "+result+" Any input already entered remains.",android.widget.Toast.LENGTH_SHORT).show();
     }
    }
   }
   tickLast=now;
   int stop=debugStopEvent(handle);
   if(handle==stopHandle && (stop>>>1)!=(previousDebugStop>>>1) && !running(handle) && sidePane!=null){
    paused=true;
    int tool=(stop&1)!=0 ? PANE_PROGRAM_DEBUGGER : PANE_DEBUGGER;
    if(!sidePaneShowing(tool) && page!=tool && !paneRoute(tool))showPage(tool);
    if(tool==PANE_DEBUGGER){
     DebugScreen screen=sidePaneShowing(tool)?debugPaneScreen:debugScreen;
     if(screen!=null && screen.tab!=DebugScreen.TAB_EXECUTION)screen.select(DebugScreen.TAB_EXECUTION);
    }
   }
   previousDebugStop=stop;stopHandle=handle;
   boolean visible=page==PANE_PROGRAM_DEBUGGER || sidePaneShowing(PANE_PROGRAM_DEBUGGER);
   if(programListingVisible && !visible)debugHideProgram(handle);
   programListingVisible=visible;
   if(registerEditor!=null)registerEditor.frame(now);
   // The HP-67 and HP-97 finish a read during emulation, after the file picker returns.
   if("67".equals(model)||"97".equals(model))programMemory.cardChanged();
   /* The face is drawn when something shown changed (Calculator.wantsDraw), not at every display frame:
      the simulation above still ticks every frame, at the same times, so programs, timers, alarms and
      sound run as before. drawContinuously (the tests) draws every frame as the app used to. */
   framesRun++;
   boolean drawNow=view.getVisibility()==View.VISIBLE&&(drawContinuously||view.wantsDraw());
   if(drawNow)view.postInvalidateOnAnimation();
   if(auditDraw&&view.getVisibility()==View.VISIBLE)view.audit(drawNow);
   /* The debugger report refreshes for whichever surface shows it: the
      pager's page, or the side pane's Debugger tool beside the calculator. */
   boolean debugger=page==2&&debugScreen!=null
    ||sidePaneShowing(PANE_DEBUGGER)||page==PANE_PROGRAM_DEBUGGER||sidePaneShowing(PANE_PROGRAM_DEBUGGER);
   if(debugger&&now-debugRefreshLast>250000000L){debugRefreshLast=now;refreshDebugger();}
   if((page==PANE_STACK||sidePaneShowing(PANE_STACK))&&now-stackRefreshLast>=250000000L){
    stackRefreshLast=now;refreshStack();
   }
   if((page==PANE_NUT_RAM||sidePaneShowing(PANE_NUT_RAM))&&now-nutRamRefreshLast>=250000000L){
    nutRamRefreshLast=now;refreshNutRam();
   }
   if(view.active&&now-quietChecked>=200000000L){quietChecked=now;saveQuietly(now);}
   if(wandPanel!=null&&(page==PANE_WAND||sidePaneShowing(PANE_WAND))&&now-wandRefreshLast>=500000000L){
    wandRefreshLast=now;wandPanel.refresh();
   }
   PrinterPane printer=page==PANE_PRINTER?pagerPrinter:sidePaneShowing(PANE_PRINTER)?printerPane:null;
   if(printer!=null&&now-printerRefreshLast>250000000L){
    printerRefreshLast=now;printer.refresh();
   }
   android.view.Choreographer.getInstance().postFrameCallback(this);
  }
 };
 @Override public void onCreate(Bundle saved){
  setOpenPreview(true);   /* Faces open as a thumbnail; the view paints each once, at its size */
 super.onCreate(saved);
 screenConfig.setTo(getResources().getConfiguration());
 // Remembered full screen from the first frame: applySystemBars() runs from onResume (before the first
 // frame) and onWindowFocusChanged. Not here: before a content view exists Window.setDecorFitsSystemWindows /
 // getInsetsController throw an NPE on Android 15 (a launch crash found by the 0.19 Android gate).
  registerEditor=new RegisterEditor(this,saved==null?null:saved.getString("register-drafts"));
  if(saved!=null)programMemory.restoreDraft(saved.getBundle("program-draft"));
  /* From Recents, a shortcut's intent comes again: by then another calculator can have been chosen. */
  boolean again=getIntent()!=null&&(getIntent().getFlags()&Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY)!=0;
  String asked=getIntent()==null||again?null:getIntent().getStringExtra(EXTRA_MODEL);
  if(saved!=null){
   asked=saved.getString("active-model",asked);
   modules.pendingModel=saved.getString("pending-module-model");
   wandInput=saved.getString("wand-input","");
   modules.pendingPort=saved.getInt("pending-module-port");
   hp75Drive=saved.getInt("hp75-drive")==1?1:0;   /* the drive a Mount or Export picker was opened for */
  }
  model=asked!=null?asked:getPreferences(0).getString("model","15c");
  lpKeepAwake(getPreferences(0).getBoolean(LP_NO_SLEEP,false));
  hostClocks(hostClock(getPreferences(0))?1:0);
  {String font=getPreferences(0).getString(HP75_SCREEN_FONT,null);String[] fonts=hp75ScreenFontNames();
   for(int i=0;font!=null&&i<fonts.length;i++)if(font.equals(fonts[i]))hp75ScreenFont(0,i);}
  {String font=getPreferences(0).getString(HP41_DISPLAY_FONT,null);String[] fonts=hp41FontNames();
   for(int i=0;font!=null&&i<fonts.length;i++)if(font.equals(fonts[i]))hp41Font(0,i);}
  lpGuise(getPreferences(0).getBoolean(LP_GUISE,true));
  /* asked: a launcher shortcut; finishStartup checks it exists */
  if(saved!=null){paused=saved.getBoolean("paused",false);page=saved.getInt("page",0);cardText=saved.getBoolean("card-text",false);}
  try {
   final long stamp=getPackageManager().getPackageInfo(getPackageName(),0).lastUpdateTime;

   Set<String> pacPackages=FaceplatePacs.packages(this);
   if(assetsReady(stamp)&&pacPackages.isEmpty()){
    faceplatePacs=FaceplatePacs.discover(this,pacPackages);
    finishStartup();return;
   }
   TextView progress=new TextView(this);progress.setText("Preparing calculators…");progress.setTextColor(Color.WHITE);
   progress.setGravity(Gravity.CENTER);setContentView(progress);
   // A relaunch or a configuration change not handled in place may create a
   // second Activity while the first extraction is running. Serialize copies
   // and publish the stamp only after success.
   new Thread(()->{
    try{
     synchronized(ASSET_COPY_LOCK){
      if(!assetsReady(stamp)){
       copyAssets("calculators",new File(getFilesDir(),"calculators"));
       for(String name:new String[]{"faceplates","modules","models.json"})
        copyAssets(name,new File(getFilesDir(),name));
       /* The private folder keeps the name pacs: it also holds the user's own library (user-created). */
       copyAssets("cards",new File(getFilesDir(),"pacs"));
       copyAssets("programs",new File(getFilesDir(),"programs")); /* Program Library */
       copyAssets("overlays",new File(getFilesDir(),"overlays")); /* keyboard overlays */
       if(!getPreferences(0).edit().putLong("assets/update",stamp).commit())
        throw new IOException("Cannot record calculator installation");
      }
      faceplatePacs=FaceplatePacs.discover(this,pacPackages);
     }
     runOnUiThread(()->{if(!isDestroyed()&&!isFinishing())try{finishStartup();}catch(IOException ex){startupError(ex);}});
    }catch(IOException ex){runOnUiThread(()->{if(!isDestroyed()&&!isFinishing())startupError(ex);});}
   },"calculator-assets").start();
  }catch(android.content.pm.PackageManager.NameNotFoundException|IOException ex){startupError(ex);}
 }
 private boolean assetsReady(long stamp){
  return getPreferences(0).getLong("assets/update",-1)==stamp&&
   new File(getFilesDir(),"models.json").isFile()&&new File(getFilesDir(),"pacs").isDirectory()
   &&new File(getFilesDir(),"programs/library.xml").isFile()
   &&new File(getFilesDir(),"overlays/overlays.xml").isFile();
 }
 private void startupError(Exception ex){
  dialogs.builder().setMessage(ex.toString()).setPositiveButton("Close",(d,w)->finish()).show();
 }
 private void finishStartup()throws IOException{
   /* The HP-75C's HP-IL devices (doc/native/hp75.md), as last chosen, for every HP-75 opened from
      here on. On every start: they were set only where the calculators are prepared on their own
      thread, so an ordinary start opened the HP-75 with no drive and no printer on the loop. */
   hp75HpilApply();
   /* Before a calculator opens: an HP-41's saved state names its overlay. */
   String overlayError=overlayLibraryOpen(new File(getFilesDir(),"overlays/overlays.xml").getPath());
   if(overlayError!=null)android.util.Log.w("Nonpareil","Overlays: "+overlayError);
   cardLibrary=new CardLibrary(this);cardLibrary.read();
   models=scanModels();
   if(models.length==0)throw new IOException("No calculator skins are installed");
   if(!Arrays.asList(models).contains(model))model=Arrays.asList(models).contains("15c")?"15c":models[0];
   if(select(model)){
    for(String prior:models){
     File note=saveNote(prior);
     if(note.isFile()){
      message("The last session on the "+calculatorName(prior)+" may not have saved. Check your work and available storage.");
      if(!prior.equals(model))note.delete();
     }
    }
    if(resumed)prepareSaveNote();
    pause(handle,paused||!resumed);view.active=resumed;
    tickLast=System.nanoTime();
    android.view.Choreographer.getInstance().removeFrameCallback(frameCallback);
    if(resumed)android.view.Choreographer.getInstance().postFrameCallback(frameCallback);
    registerEditor.restoreVisibility();
    applyContinuity();
    if(resumed)programMemory.offerDraft();
    deliverWaitingResult();
   }
   if(!cardLibrary.unreadable.isEmpty())message("The card library cannot read:\n"+cardLibrary.unreadable+"\n\nThe files are kept.");
 }
 void copyAssets(String name,File out)throws IOException{
  String[] list=getAssets().list(name);
  if(list!=null&&list.length>0){if(!out.isDirectory()&&!out.mkdirs())throw new IOException("Cannot create "+out);for(String s:list)copyAssets(name+"/"+s,new File(out,s));}
  else try(InputStream in=getAssets().open(name);OutputStream dest=new FileOutputStream(out)){byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1)dest.write(b,0,n);}
 }
 /** Installed skins for the current model: generated siblings under
     files/calculators plus imported bundles under files/skins. */
 
 
 
 private String statePath(){return new File(getFilesDir(),model+".nst").getPath();}
 private boolean save(){return saveFor(model);}
 // Leave a marker while the calculator is live. A full disk can prevent even a tiny write on Home.
 private File saveNote(String name){return new File(getFilesDir(),name+".saving");}
 private void prepareSaveNote(){
  try{saveNote(model).createNewFile();}
  catch(IOException ex){Toast.makeText(this,"Storage unavailable. Check space before leaving the calculator.",Toast.LENGTH_LONG).show();}
 }
 private int bootCount(){return android.provider.Settings.Global.getInt(getContentResolver(),android.provider.Settings.Global.BOOT_COUNT,-1);}
 private static TimeContinuity.Stamp readStamp(android.content.SharedPreferences p){
  if(!p.contains(TimeContinuity.MODEL))return null;
  return new TimeContinuity.Stamp(p.getString(TimeContinuity.MODEL,null),p.getLong(TimeContinuity.WALL,0),p.getLong(TimeContinuity.REALTIME,0),
   p.getInt(TimeContinuity.BOOT,-1),p.getLong(TimeContinuity.PROCESS,0),p.getBoolean(TimeContinuity.RUNNING,false));
 }
 private static void clearStamp(android.content.SharedPreferences.Editor e){
  e.remove(TimeContinuity.MODEL).remove(TimeContinuity.WALL).remove(TimeContinuity.REALTIME).remove(TimeContinuity.BOOT).remove(TimeContinuity.PROCESS).remove(TimeContinuity.RUNNING);
 }
 /** Records when the live calculator stopped, together with its saved state.
     Without a saved state there is no consistent starting point, so the stamp
     is cleared instead. */
 private void stampContinuity(boolean saved){
  android.content.SharedPreferences.Editor e=getPreferences(0).edit();
  if(saved&&handle!=0)
   e.putString(TimeContinuity.MODEL,model).putLong(TimeContinuity.WALL,System.currentTimeMillis())
    .putLong(TimeContinuity.REALTIME,SystemClock.elapsedRealtime()).putInt(TimeContinuity.BOOT,bootCount())
    .putLong(TimeContinuity.PROCESS,PROCESS_TOKEN).putBoolean(TimeContinuity.RUNNING,!paused);
  else clearStamp(e);
  e.commit();
 }
 /** Forwards background or closed-app time once, after the calculator is live
     and resumed, through np_tick's constant-time Time-module catch-up. Past-due
     alarms are then handled by the Time ROM itself. */
 private void applyContinuity(){
  if(handle==0||!resumed)return;
  android.content.SharedPreferences prefs=getPreferences(0);
  /* With "Clock from the Computer" on, the core sets the clock
     from the computer on activation (an HP-41's or an HP-75's, whichever was
     away); the stamp's catch-up would then count the time away twice. */
  if(clocksActivated(handle)){
   android.content.SharedPreferences.Editor cleared=prefs.edit();clearStamp(cleared);cleared.commit();
   lastContinuityNanos=0;lastContinuity="clock from the computer";
   android.util.Log.i("NonpareilTime","model="+model+" "+lastContinuity);
   return;
  }
  TimeContinuity.Stamp stamp=readStamp(prefs);
  if(stamp==null)return;
  android.content.SharedPreferences.Editor e=prefs.edit();clearStamp(e);e.commit();
  long start=System.nanoTime();
  TimeContinuity.Decision d=TimeContinuity.decide(stamp,model,System.currentTimeMillis(),SystemClock.elapsedRealtime(),
   bootCount(),PROCESS_TOKEN,prefs.getBoolean(TimeContinuity.KEEP,true));
  if(d.seconds>0){
   if(paused||!running(handle))d=TimeContinuity.none("calculator is paused now");
   else if(!timeModule(handle))d=TimeContinuity.none("no Time module");
   else if(prefs.getFloat(speedPref(model),1f)==0f)d=TimeContinuity.none("Maximum speed has no wall-clock catch-up");
   else{tick(handle,d.seconds);tickLast=System.nanoTime();}
  }
  lastContinuityNanos=System.nanoTime()-start;lastContinuity=d.toString();
  android.util.Log.i("NonpareilTime","model="+model+" "+lastContinuity+" tookUs="+lastContinuityNanos/1000);
 }
 private String[] skinLabels(String forModel){
  Set<String> labels=new TreeSet<>(Arrays.asList(CalculatorBundle.skinLabels(getFilesDir(),forModel)));
  faceplatePacs.addLabels(forModel,labels);
  return labels.toArray(new String[0]);
 }
 private final Map<String,Integer> skinOrientations=new HashMap<>();
 private int orientationOf(String forModel,String label){return traitsOf(forModel,label)&3;}
 private int traitsOf(String forModel,String label){
  File file=resolveKml(forModel,label);
  String key=file.getPath()+":"+file.lastModified()+":"+file.length();
  Integer value=skinOrientations.get(key);
  if(value==null){value=skinTraits(file.getPath());skinOrientations.put(key,value);}
  return value;
 }
 private String[] familyPair(String forModel,String selected){
  Map<String,Integer> directions=new TreeMap<>();
  for(String label:skinLabels(forModel))directions.put(label,orientationOf(forModel,label));
  directions.put("natural",orientationOf(forModel,"natural"));
  return CalculatorBundle.orientationPair(directions,selected);
 }
 /** The faces a model has, by folder. A model needs
  *  only its adaptive folder (faceplates/<id>-adaptive/<id>.kml); the stock
  *  bitmap folder (faceplates/<id>/<id>.kml, or calculators/<id>/<id>.kml for an
  *  imported calculator) and its variants are optional. */
 boolean hasStock(String forModel){return new File(getFilesDir(),"faceplates/"+forModel+"/"+forModel+".kml").isFile()||new File(getFilesDir(),"calculators/"+forModel+"/"+forModel+".kml").isFile();}
 boolean hasAdaptive(String forModel){return new File(getFilesDir(),"faceplates/"+forModel+"-adaptive/"+forModel+".kml").isFile();}
 /** The folder name's model: "15c-adaptive" is the 15C's adaptive face, "15c"
  *  its stock skin (a folder is a model only if it holds <model>.kml, so
  *  15c-portrait-adaptive and 15c-portrait, which hold 15c.kml, are not). */
 static String modelOfFolder(String dir){return dir.endsWith("-adaptive")?dir.substring(0,dir.length()-9):dir;}
 /** The skin a stored choice opens. "auto" (the default) is the adaptive face
  *  or the stock pair for a model without one; "stock" is the stock
  *  pair following rotation (what Auto was before); "natural" the stock face;
  *  any other label that skin. Without a stock folder the stock choices fall
  *  back to the adaptive face. A remembered appearance
  *  variant wins — its folder is a skin of the model, neither the adaptive
  *  face nor an orientation twin — and the choice is kept per model. */
 static final String VARIANT_PREF="variant/";
 /** The emulation speed is remembered per model (pref key
  *  "speed/<model>", like the variant and skin choices); a model with no
  *  saved speed runs at 1x. */
 static String speedPref(String forModel){return "speed/"+forModel;}
 float savedSpeed(String forModel){return getPreferences(0).getFloat(speedPref(forModel),1f);}
 /** A model's appearance variants for its Variant menu: in the order
 *  models.json lists them, as the web's menu does (the HP-35's versions newest first, Version 3,
 *  2, 1 after its default face, Version 4); a folder the catalog does not list follows by name. */
 private String[] variantLabels(String forModel){
  ArrayList<String> order=new ArrayList<>();
  JSONObject entry=catalogEntry(forModel);
  JSONArray listed=entry==null?null:entry.optJSONArray("appearance_variants");
  for(int i=0;listed!=null&&i<listed.length();i++){
   JSONObject variant=listed.optJSONObject(i);
   if(variant!=null)order.add(variant.optString("variant",""));
  }
  order.retainAll(Arrays.asList(skinLabels(forModel)));
  return order.toArray(new String[0]);
 }
 private String resolveSkin(String forModel){
  String variant=getPreferences(0).getString(VARIANT_PREF+forModel,"");
  String stored=getPreferences(0).getString("skin/"+forModel,"auto");
  boolean stock=hasStock(forModel),adaptive=hasAdaptive(forModel);
  if(!stored.equals("auto")&&!stored.equals("stock")&&!stored.equals("natural")&&!Arrays.asList(skinLabels(forModel)).contains(stored))stored="auto";
  List<String> variants=Arrays.asList(variantLabels(forModel));
  if((stored.equals("auto")||stored.equals("adaptive"))&&variants.contains(variant))return variant;
  if(stored.equals("auto")&&adaptive)return "adaptive";
  if((stored.equals("stock")||stored.equals("natural"))&&!stock)return adaptive?"adaptive":"natural";
  if(stored.equals("natural"))return stored;
  String selected=stored.equals("auto")||stored.equals("stock")?"natural":stored;
  String[] pair=familyPair(forModel,selected);
  int want=getResources().getConfiguration().orientation==android.content.res.Configuration.ORIENTATION_LANDSCAPE?1:2;
  if(pair[1]!=null&&pair[2]!=null)return pair[want];
  return selected;
 }
/** "Lock orientation" freezes whichever layout is
 *  visible when it is set — the face stays that orientation and the screen
 *  keeps following the phone, so rotating letterboxes the locked layout,
 *  upright, into the new bounds (the core's np_set_render_size picks the
 *  locked face whatever the shape and letterboxes it). Unlocking resumes the
 *  normal reflow by view shape. Stored per calculator as
 *  orientation-lock/<id> = "L" or "P". */
static final String ORIENTATION_LOCK="orientation-lock/";
private char savedLock(String forModel){
 String v=getPreferences(0).getString(ORIENTATION_LOCK+forModel,"");
 return v.equals("L")?'L':v.equals("P")?'P':0;
}
// A manual rotation holds the selected layout until the screen orientation
// changes. A saved lock continues to hold the chosen layout across rotations.
private char manualFaceOrientation;
private int manualScreenOrientation;
private void applyOrientationLock(){
 manualFaceOrientation=0;
 if(handle!=0&&adaptive(handle))setOrientationLock(handle,savedLock(model));
}
private void saveOrientationLock(char lock){
 android.content.SharedPreferences.Editor prefs=getPreferences(0).edit();
 if(lock!=0)prefs.putString(ORIENTATION_LOCK+model,String.valueOf(lock));
 else prefs.remove(ORIENTATION_LOCK+model);
 prefs.apply();
}
private void updateFaceOrientation(char orientation){
 setOrientationLock(handle,orientation);
 // The same Calculator draws the new layout and keeps its live session.
 applySkinOrientation();
 view.requestLayout();view.invalidate();
 if(drawer!=null)drawer.resize();
}
/** "Keep default proportions" draws an adaptive face at
 *  its design ratio inside the view instead of stretching it to the screen
 *  (Android's answer to Win32's Keep Proportions, which constrains the
 *  window instead). Per calculator, and per orientation:
 *  proportions/<id>/<L or P>. */
static final String PROPORTIONS="proportions/";
/** View &gt; Magnify display, per calculator and orientation:
 *  magnify-orientation/&lt;id&gt;/&lt;L or P&gt;. */
private static final String MAGNIFY_DISPLAY="magnify-orientation/";
/** Compact mode, per model: compact/&lt;id&gt;. */
private static final String COMPACT_MODE="compact/";
/** Help > Show keyboard mappings, per model: keymap-labels/&lt;id&gt;. */
private static final String KEYMAP_LABELS="keymap-labels/";
/** The orientation whose proportions setting applies now: the locked one,
 *  else the screen's. */
char faceOrientation(){
 char lock=handle!=0&&adaptive(handle)&&twoOrientations(handle)?(char)orientationLock(handle):0;
 if(lock!=0)return lock;
 return getResources().getConfiguration().orientation==android.content.res.Configuration.ORIENTATION_LANDSCAPE?'L':'P';
}
/** On for every face until the user turns it off. The setting is stored only when
 *  the menu item is chosen, so a calculator and orientation whose setting was never chosen (a new
 *  install, or an older one never changed) keeps the default; a stored choice, on or off, is kept. */
static final boolean KEEP_PROPORTIONS_DEFAULT=true;
boolean keepProportions(){return keepProportions(faceOrientation());}
boolean keepProportions(char face){return getPreferences(0).getBoolean(PROPORTIONS+model+"/"+face,KEEP_PROPORTIONS_DEFAULT);}
/* How long laying out and painting an adaptive face takes on this device, in
   milliseconds per million pixels (the last layouts' running mean; none measured yet: assume
   long), so the spinner shows only before a layout that is expected to take over 300 ms. */
static final String FACE_LAYOUT_RATE="face-layout-ms-per-megapixel";
ProgressBar faceProgress;
double faceLayoutMillis(double pixels){
 float rate=getPreferences(0).getFloat(FACE_LAYOUT_RATE,-1);
 return rate<0?Double.POSITIVE_INFINITY:rate*pixels/1e6;
}
void faceLaidOut(double millis,double pixels,int kept){
 if(kept!=0){android.util.Log.i("Nonpareil","face layout "+Math.round(millis)+" ms for "+Math.round(pixels/1e3)/1e3+" Mpx ("+(kept==1?"faceplate kept":"faceplate being painted ahead")+")");return;}
 if(pixels<1e5)return;   /* a thumbnail says little about the full face */
 float rate=getPreferences(0).getFloat(FACE_LAYOUT_RATE,-1),now=(float)(millis*1e6/pixels);
 getPreferences(0).edit().putFloat(FACE_LAYOUT_RATE,rate<0?now:(rate+now)/2).apply();
 android.util.Log.i("Nonpareil","face layout "+Math.round(millis)+" ms for "+Math.round(pixels/1e3)/1e3+" Mpx");
}
void faceProgress(boolean on){if(faceProgress!=null)faceProgress.setVisibility(on?View.VISIBLE:View.GONE);}
/* The other orientation is painted ahead after a calculator opens: once a face is
   laid out at a new size, the faceplate the other orientation would show is painted in the
   background (np_paint_ahead: one thread at the lowest priority, stopped by another face, overlay
   or Magnify Display; one extra faceplate in memory), and the first rotation takes it as later
   ones take the kept one. Its size: the free area the other orientation had the last time it was
   shown at this window size, else this one's turned, the system bars keeping their sides. */
static final String FACE_AREA="face-area/";   // per screen orientation L or P: "windowW windowH areaW areaH"
private final int[] faceAreaStored=new int[4];
char screenOrientation(){return getResources().getConfiguration().orientation==android.content.res.Configuration.ORIENTATION_LANDSCAPE?'L':'P';}
void rememberFaceArea(int windowW,int windowH,int rw,int rh){
 int[] v={windowW,windowH,rw,rh};
 if(Arrays.equals(v,faceAreaStored))return;
 System.arraycopy(v,0,faceAreaStored,0,4);
 getPreferences(0).edit().putString(FACE_AREA+screenOrientation(),windowW+" "+windowH+" "+rw+" "+rh).apply();
}
int[] otherFaceArea(int windowW,int windowH,int rw,int rh){
 String[] v=getPreferences(0).getString(FACE_AREA+(screenOrientation()=='L'?'P':'L'),"").split(" ");
 try{
  if(v.length==4&&Integer.parseInt(v[0])==windowH&&Integer.parseInt(v[1])==windowW)
   return new int[]{Integer.parseInt(v[2]),Integer.parseInt(v[3])};
 }catch(NumberFormatException ignored){}
 return new int[]{windowH-(windowW-rw),windowW-(windowH-rh)};
}
void paintOtherOrientation(int windowW,int windowH,int rw,int rh){
 if(handle==0||view==null||!adaptive(handle)||isInMultiWindowMode())return;
 int[] area=otherFaceArea(windowW,windowH,rw,rh);
 char lock=twoOrientations(handle)?(char)orientationLock(handle):0;
 int[] size=view.faceRenderSize(area[0],area[1],keepProportions(lock!=0?lock:screenOrientation()=='L'?'P':'L'),1);
 if(size!=null&&paintAhead(handle,size[0],size[1]))
  android.util.Log.i("Nonpareil","painting ahead "+size[0]+" x "+size[1]+" for the other orientation");
}
/** Draw the printer paper in the HP printer font instead
 *  of the ROM dot pattern, as Win32's Settings > Style > Printer paper
 *  ("HP printer font (smooth)"). On by default, like the
 *  other platforms. Only the menu item writes the preference, so an absent
 *  value means never chosen and a stored false is an explicit choice of dots.
 *  On the HP-41's 82143A
 *  it is an option, off by
 *  default: that printer has its own preference (PAPER_FONT_41), where an
 *  absent value is the ROM dots and only a stored true the font
 *  (CAP_PAPER_FONT_OPTIONAL). The 82240A/B have no paper to draw. */
static final String PAPER_FONT="paper-font",PAPER_FONT_41="paper-font-41";
private static final String BLUE_PRINT_COLOR="blue-print-color";
// Same thermal ink as NP_PAPER_BLUE_RGB in native/paper_render.h.
private static final int NAVY_INK=0xff000080;
private static final ColorMatrixColorFilter NAVY_ROLL_FILTER=new ColorMatrixColorFilter(new float[]{
 (255-Color.red(NAVY_INK))/255f,0,0,0,Color.red(NAVY_INK),
 0,(255-Color.green(NAVY_INK))/255f,0,0,Color.green(NAVY_INK),
 0,0,(255-Color.blue(NAVY_INK))/255f,0,Color.blue(NAVY_INK),
 0,0,0,1,0
});
private boolean bluePrintColor(){return getPreferences(0).getBoolean(BLUE_PRINT_COLOR,false);}
private static void colorPaperDots(int[] dots,int ink){
 for(int i=0;i<dots.length;i++)if(dots[i]==ink)dots[i]=NAVY_INK;
}
static final int CAP_PAPER_TEXT=2048;   // native/app.h NP_CAP_PAPER_TEXT
static final int CAP_PAPER_FONT_OPTIONAL=4096;   // native/app.h NP_CAP_PAPER_FONT_OPTIONAL
boolean paperFontEnabled(){return getPreferences(0).getBoolean(PAPER_FONT,true);}
/** Whether the paper is drawn in the font on the open calculator now: its
 *  own printer's choice. */
boolean paperFontOn(){return (capabilities(handle)&CAP_PAPER_FONT_OPTIONAL)!=0?getPreferences(0).getBoolean(PAPER_FONT_41,false):paperFontEnabled();}
 /** The screen turns with the phone whatever the face. A pair of
  *  bitmap faces switches with it (resolveSkin), an adaptive face follows it
  *  unless its orientation is locked, and a faceplate
  *  with one orientation (the 97's Photo face, say) is shown that way, fitted
  *  to the screen however the phone is held, as a locked face is. It used to
  *  turn the screen to its orientation and hold it there. */
 private void applySkinOrientation(){
  int requested=android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER;
  if(getRequestedOrientation()!=requested)setRequestedOrientation(requested);
 }
 /** "adaptive" and the other "-adaptive" faces: skins drawn by native/face.c,
     which picks the face that fits the view, so they rotate freely. */
 static boolean adaptiveLabel(String label){return label.equals("adaptive")||label.endsWith("-adaptive");}
 /** The short name a Variant menu shows for a face (150): its KML "label"
  *  ("Gold", "Version 2"), else its title. The model's number is not in it. */
 private String variantName(String forModel,String label){
  String title=null;
  try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(resolveKml(forModel,label)),"UTF-8"))){
   String line;while((line=in.readLine())!=null){
    line=line.trim();
    if(line.startsWith("label")){String v=line.replaceFirst("^label\\s+","").replaceAll("^\"|\"$","");if(!v.isEmpty())return v;}
    if(line.startsWith("title")&&title==null){String v=line.replaceFirst("^title\\s+","").replaceAll("^\"|\"$","");if(!v.isEmpty())title=v;}
   }
  }catch(IOException ignored){}
  return title!=null?title:forModel.toUpperCase();
 }
 private String skinTitle(String forModel,String label){
  File pac=faceplatePacs.get(forModel,label);
  if(pac!=null && pac.equals(resolveKml(forModel,label))){
   String title=faceplatePacs.title(forModel,label);
   return title!=null?title:variantName(forModel,label);
  }
  if(adaptiveLabel(label)){
   // The adaptive skin's name is its KML title ("15C Extended Memory"),
   // as on Win32 and the web; without the word "Adaptive".
   File kml=resolveKml(forModel,label);
   try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(kml),"UTF-8"))){
    String line;while((line=in.readLine())!=null){line=line.trim();if(line.startsWith("title")){String t=line.replaceFirst("^title\\s+","").replaceAll("^\"|\"$","");if(!t.isEmpty())return modelTitle(t);}}
   }catch(IOException ignored){}
   return calculatorName(forModel);
  }
  int direction=orientationOf(forModel,label);
  String title=direction==1?"Horizontal":direction==2?"Vertical":"Unknown orientation";
  String family=CalculatorBundle.skinFamily(label);
  return family.isEmpty()?title:family+" — "+title;
 }
 /** The app's own ROM (NCD) for a model. */
 private String romFor(String forModel){
  File stock=new File(getFilesDir(),"calculators/"+forModel+"/"+forModel+".ncd");
  return stock.isFile()?stock.getPath():null;
 }
 /* The answer 4: the user's own overlays, .nov files in the app's folder
    Android/data/org.nonpareil.plus/files/overlays (a file manager or USB reaches it), join the
    View > Overlay list as My Overlays in their keyboard's family. They are read before a
    calculator opens, only when the folder changed; the log tells the time it took. */
 private String userOverlaysSeen="";
 private void refreshUserOverlays(){
  long start=SystemClock.elapsedRealtimeNanos();
  File dir=getExternalFilesDir("overlays");
  File[] files=dir==null?null:dir.listFiles((d,n)->n.endsWith(".nov"));
  if(files==null)files=new File[0];
  Arrays.sort(files);
  StringBuilder seen=new StringBuilder();
  for(File f:files)seen.append(f.getName()).append('/').append(f.length()).append('/').append(f.lastModified()).append(';');
  if(seen.toString().equals(userOverlaysSeen)){
   android.util.Log.i("Nonpareil","User overlays: "+files.length+" unchanged, "+(SystemClock.elapsedRealtimeNanos()-start)/1000+" us");
   return;
  }
  userOverlaysSeen=seen.toString();
  File root=new File(getFilesDir(),"overlays"),mine=new File(root,"mine");
  File[] old=mine.listFiles();
  if(old!=null)for(File f:old)f.delete();
  Map<String,StringBuilder> groups=new HashMap<>();
  if(files.length>0&&(mine.isDirectory()||mine.mkdirs()))
   for(File f:files){
    if(f.length()>8L*1024*1024||!f.getName().matches("[^\\\\/:\"<>&]+"))continue;
    String family=null;
    try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(f),StandardCharsets.UTF_8));
        OutputStream out=new FileOutputStream(new File(mine,f.getName()))){
     String line;
     while((line=in.readLine())!=null){
      if(family==null&&line.startsWith("family "))family=line.substring(7).trim().split("\\s+")[0];
      out.write((line+"\n").getBytes(StandardCharsets.UTF_8));
     }
    }catch(IOException ex){continue;}
    /* The index holds the three keyboard families only (np_overlay_library_open): a file that
       names another one would make the core refuse the whole index, the shipped overlays too. */
    if(family==null||!family.matches("41|voyager|hp75")){
     android.util.Log.w("Nonpareil","User overlay "+f.getName()+" left out: it needs family 41, voyager or hp75");
     continue;
    }
    groups.computeIfAbsent(family,k->new StringBuilder()).append("<overlay file=\"mine/").append(f.getName()).append("\"/>");
   }
  File shipped=new File(root,"overlays.xml"),index=shipped;
  if(!groups.isEmpty())try{
   String xml=new String(java.nio.file.Files.readAllBytes(shipped.toPath()),StandardCharsets.UTF_8);
   for(Map.Entry<String,StringBuilder> g:groups.entrySet()){
    String head="<family name=\""+g.getKey()+"\">",group="<group name=\"My Overlays\">"+g.getValue()+"</group>";
    int at=xml.indexOf(head);
    if(at>=0){at=xml.indexOf("</family>",at);xml=xml.substring(0,at)+group+xml.substring(at);}
    else xml=xml.replace("</overlays>",head+group+"</family></overlays>");
   }
   index=new File(root,"with-mine.xml");
   try(OutputStream out=new FileOutputStream(index)){out.write(xml.getBytes(StandardCharsets.UTF_8));}
  }catch(IOException ex){index=shipped;}
  String error=overlayLibraryOpen(index.getPath());
  if(error!=null)android.util.Log.w("Nonpareil","Overlays: "+error);
  /* A refused index leaves the core with no overlays at all: the shipped ones stay without the user's. */
  if(error!=null&&index!=shipped){
   error=overlayLibraryOpen(shipped.getPath());
   if(error!=null)android.util.Log.w("Nonpareil","Overlays: "+error);
  }
  android.util.Log.i("Nonpareil","User overlays: "+files.length+" read, "+(SystemClock.elapsedRealtimeNanos()-start)/1000+" us");
 }
 /** Opens a KML; one without its NCD beside it (an imported skin) takes the app's ROM. */
 private long openSkin(String forModel,File kml){
  String name=kml.getName();
  if(new File(kml.getParentFile(),name.substring(0,name.length()-4)+".ncd").isFile())return open(kml.getPath());
  return openRom(kml.getPath(),romFor(forModel));
 }
 private File resolveKml(String forModel,String skin){
  File pac=faceplatePacs.get(forModel,skin);
  if(pac!=null){
   for(String root:new String[]{"skins","faceplates"}){
    File preferred=new File(getFilesDir(),root+"/"+forModel+"-"+skin+"/"+forModel+".kml");
    if(preferred.isFile())return preferred;
   }
   return pac;
  }
  return CalculatorBundle.resolveSkinKml(getFilesDir(),forModel,skin);
 }
 private String statePathFor(String forModel){return new File(getFilesDir(),forModel+".nst").getPath();}
 private String paperPath(String forModel){return new File(getFilesDir(),forModel+".paper").getPath();}
 private void paperNotice(String text){Toast.makeText(this,text,Toast.LENGTH_LONG).show();}
 private boolean unreadPaper;
 private int emptyPaperRevision;
 private boolean savePaper(String forModel){
  String path=paperPath(forModel);
  if(unreadPaper){
   // Leave it in place for a retry until the user actually changes the new roll.
   if(paperRevision(handle)==emptyPaperRevision)return true;
   File roll=new File(path);
   if(!roll.isFile())return false;
   File kept=new File(getFilesDir(),forModel+"-unread-"+java.util.UUID.randomUUID()+".paper");
   if(!roll.renameTo(kept))return false;
   unreadPaper=false;
   paperNotice("The previous paper is kept in "+kept.getName()+".");
  }
  return paperFile(handle,path,true);
 }
 private byte[] lastAuto;
 private static byte[] fingerprint(File file){
  try(InputStream in=new FileInputStream(file)){
   java.security.MessageDigest digest=java.security.MessageDigest.getInstance("SHA-256");
   byte[] chunk=new byte[65536];int n;
   while((n=in.read(chunk))!=-1)digest.update(chunk,0,n);
   return digest.digest();
  }catch(IOException ex){return null;}
  catch(java.security.NoSuchAlgorithmException ex){throw new AssertionError(ex);}
 }
 /** A file may have changed behind a live calculator, even with the same size and date. */
 private boolean saveAutomatic(boolean held,boolean reset){
  File file=new File(statePath());
  boolean refused=getPreferences(0).getBoolean(refusedKey(file),false);
  if(file.exists()&&(refused||lastAuto==null||!Arrays.equals(lastAuto,fingerprint(file)))){
   try{StateBackups.setAside(getFilesDir(),model,file);}
   catch(IOException ex){return false;}
   Toast.makeText(this,"The previous state file was kept under Open state…",Toast.LENGTH_LONG).show();
  }
  boolean ok=reset?factoryReset(handle,file.getPath()):held?stateHeld(handle,file.getPath()):state(handle,file.getPath(),true);
  if(ok){
   lastAuto=fingerprint(file);
   if(refused)getPreferences(0).edit().remove(refusedKey(file)).apply();
  }
  return ok;
 }
 private boolean saveFor(String forModel){
  if(handle==0)return true;
  if(!saveAutomatic(false,false)){
   Toast.makeText(this,"Cannot save state. The previous state file was preserved.",Toast.LENGTH_LONG).show();
   return false;
  }
  if(savePaper(forModel)){savedReplacement();return true;}
  paperNotice("Cannot save printer paper. The previous paper file was preserved.");
  return false;
 }
 /** What Save state wrote, for Restore state. The automatic save has a file of its own and never writes here. */
 private File savedStateFile(String forModel){return new File(getFilesDir(),"saved-states/"+forModel+".nst");}
 private String refusedKey(File file){return "refused-state/"+file.getAbsolutePath();}
 private void saveState(){
  File file=savedStateFile(model);
  if(file.exists()&&getPreferences(0).getBoolean(refusedKey(file),false)){
   try{
    StateBackups.setAside(getFilesDir(),model,file);
    message("The state that could not be restored is kept under Open state…");
   }catch(IOException ex){message("Cannot keep the previous state. Save as a file instead.");return;}
  }
  if(!file.getParentFile().isDirectory()&&!file.getParentFile().mkdirs()||!state(handle,file.getPath(),true)){
   Toast.makeText(this,"Cannot save state. The previous state file was preserved.",Toast.LENGTH_LONG).show();return;
  }
  getPreferences(0).edit().remove(refusedKey(file)).apply();
  save();
 }
 /** The calculator in front opened with what was saved of it, or with a state file. */
 private boolean holdsSaved;
 /** The contents of the state file it was opened with last. The same file again, with nothing done since, needs no backup:
  *  it would push out the others. */
 private byte[] openedState;
 private static byte[] contents(File file){
  try{return java.nio.file.Files.readAllBytes(file.toPath());}catch(IOException ex){return null;}
 }
 // Several opens may precede the next successful save. Keep their sources and backups until then.
 private final Set<File> pendingBackups=new HashSet<>();
 private void savedReplacement(){
  if(pendingBackups.isEmpty())return;
  // state() has flushed, synced and renamed the file. Check that we can read it back for this model.
  if(model.equals(stateCalculator(new File(statePath())))){
   for(File file:StateBackups.list(getFilesDir(),model))
    if(getPreferences(0).getBoolean(refusedKey(file),false))pendingBackups.add(file);
   StateBackups.prune(getFilesDir(),model,pendingBackups.toArray(new File[0]));
  }
  pendingBackups.clear();
 }
 private void stateOpened(byte[] state,File backup,File source){
  previousToolModel=toolModel();
  paused=!running(handle);
  stampContinuity(false);   // Time in the picker belonged to the calculator it replaced.
  view.clearVirtual();
  holdsSaved=true;openedState=state;setSaved(handle);
  if(backup!=null)pendingBackups.add(backup);
  if(getFilesDir().equals(source.getParentFile()))pendingBackups.add(source);
  getPreferences(0).edit().remove(refusedKey(source)).apply();
  cardLibrary.clearActive(model);
 }
 /** What the calculator in front holds, before a file takes its place: a backup, which Open state… offers.
  *  Null for a new one that was not used. */
 private File keepFront()throws IOException{
  if(!holdsSaved&&!used(handle))return null;
  File backup=StateBackups.ofOpenState(getFilesDir(),model);
  if(!state(handle,backup.getPath(),true)){backup.delete();throw new IOException("Cannot keep the state of the "+calculatorName(model)+".");}
  return backup;
 }
 private void importDump(File file)throws IOException{
  File backup=keepFront();
  if(dump(handle,file.getPath(),false)){
   closeSessionDialogs();
   openedState=null;
   if(backup!=null)pendingBackups.add(backup);
   message("Dump imported. Standard extended RAM was configured as needed. Press ON to resume. HP-41C/CV X-functions ROMs remain separate.");
   return;
  }
  if(backup!=null)backup.delete();
  message("Cannot import DM41 file. Check the file and select a compatible HP-41 model.");
 }
 /** Replaces the calculator in front with a state file's; a file it cannot use changes nothing. A state of another
  *  calculator opens that one, as on Linux. */
 void openState(File file){
  quiet.input(System.nanoTime());   // the automatic save follows it, as after a key
  String other=stateCalculator(file);
  // A document picker's file can be gone by the time the user answers.
  byte[] bytes=contents(file);
  if(bytes==null){restoreFailed(file);return;}
  boolean here=other==null||other.equals(model);
  beforeLeaving(here?"opening the saved state":"opening the "+calculatorName(other),()->{
   File copy=new File(getCacheDir(),"open-other.nst");
   try{
    java.nio.file.Files.write(copy.toPath(),bytes);
    if(!here){selectTimed(other,copy,file);return;}
    File backup=changed(handle)||!Arrays.equals(bytes,openedState)?keepFront():null;
    if(state(handle,copy.getPath(),false)){
     stateOpened(bytes,backup,file);
     followCalculator();
     showStateNotice(stateNotice());
    }else{
     if(backup!=null)backup.delete();
     restoreFailed(file);
    }
   }catch(IOException ex){message(ex.getMessage());}
   finally{copy.delete();}
  });
 }
 /** The calculator of ours that a state file was saved on, or null. */
 private String stateCalculator(File file){
  String name=stateFirmware(file.getPath());
  while(name!=null&&models!=null){   // "15c", or a calculator's other firmware: "15c-192"
   if(Arrays.asList(models).contains(name))return name;
   int dash=name.lastIndexOf('-');
   name=dash<0?null:name.substring(0,dash);
  }
  return null;
 }
 /** A state file through the file picker; with backups of this calculator, a list that offers them too. */
 private void openStateDialog(){
  File[] backups=StateBackups.list(getFilesDir(),model);
  if(backups.length==0){pickState();return;}
  String[] names=new String[backups.length+1];
  names[0]="Choose a file…";
  for(int i=0;i<backups.length;i++)
   names[i+1]="Backup, "+java.text.DateFormat.getDateTimeInstance(java.text.DateFormat.MEDIUM,java.text.DateFormat.SHORT).format(new Date(backups[i].lastModified()));
  dialogs.builder().setTitle("Open state").setItems(names,(d,w)->{
   if(w==0)pickState();else openState(backups[w-1]);
  }).setNegativeButton("Cancel",null).show();
 }
 private void pickState(){startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),REQUEST_OPEN_STATE);}
 private void statePicked(int request,android.net.Uri uri)throws IOException{
  File copy=new File(getCacheDir(),request==REQUEST_SAVE_STATE?STATE_EXPORT:"open-state.nst");
  if(request==REQUEST_SAVE_STATE){
   try(InputStream in=new FileInputStream(copy);OutputStream out=getContentResolver().openOutputStream(uri,"wt")){
    if(out==null)throw new IOException("Cannot open destination");
    byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1)out.write(b,0,n);
   }
   return;
  }
  try{
   try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(copy)){
    if(in==null)throw new IOException("Cannot open the file");
    byte[] b=new byte[8192];int n;long total=0;
    while((n=in.read(b))!=-1){total+=n;if(total>64*1024*1024)throw new IOException("File too large for a saved state");out.write(b,0,n);}
   }
   openState(copy);
  }finally{copy.delete();}
 }
 private QuietSave quiet=new QuietSave();
 private long quietChecked,quietPaperHandle;
 private int quietPaper;
 private boolean quietFailed;
 /** Saves the calculator in front after a quiet moment (QuietSave): a crash or an empty battery
     calls no onPause. Saving lets go of every key, the paper button and a switch being slid, so
     it waits while one of them is held, latched or still to be typed; after ten seconds of that it
     saves without letting go of them. A failure is told once, not at every try. */
 private void saveQuietly(long now){
  if(!hasWindowFocus())quiet.touched(now);   // a dialog is open; Program Memory is one and edits the calculator
  if(!quiet.due(now,handle,new String(displayText(handle),java.nio.charset.StandardCharsets.UTF_8)))return;
  if(pasteActive||view.keyWaiting())return;
  boolean held=!inputsIdle(handle);
  if(!quiet.free(now,held))return;
  long started=System.nanoTime();
  boolean ok=saveAutomatic(held,false);
  int paper=paperRevision(handle);
  if(ok&&(quietPaperHandle!=handle||quietPaper!=paper)){
   ok=savePaper(model);
   if(ok){quietPaperHandle=handle;quietPaper=paper;}
  }
  if(ok){quiet.saved(now);savedReplacement();}else quiet.failed(now);
  if(!ok&&!quietFailed)Toast.makeText(this,"Cannot save the calculator. The previous state file was preserved.",Toast.LENGTH_LONG).show();
  quietFailed=!ok;
  android.util.Log.i("Nonpareil","quiet save "+model+" "+(System.nanoTime()-started)/100000/10.0+" ms"+(held?" key down":"")+(ok?"":" failed"));
 }
 /** Transactional selection: the old calculator is saved under its own
     identity, the candidate is validated before anything is published, and
     switching only the skin keeps the current pause state and page. */
private boolean select(String next){
 long started=System.nanoTime();
 try{return selectTimed(next,null,null);}
 finally{android.util.Log.i("Nonpareil","select "+next+" "+Math.round((System.nanoTime()-started)/1e6)+" ms");}
}
private boolean selectTimed(String next,File incoming,File source){
 finishPaste(false);
  String priorModel=model;
  boolean had=handle!=0,same=had&&next.equals(priorModel);
  String proposedSkin;
  try{proposedSkin=resolveSkin(next);}catch(IllegalArgumentException ex){message(ex.getMessage());return false;}
  File proposedKml=resolveKml(next,proposedSkin);
  if(same){
   // Keep the live simulator, debugger, paper, cards and peripheral links.
   // The native transaction changes only presentation after validation.
   if(!saveFor(priorModel))return false;
   String error=changeSkin(handle,proposedKml.getPath());
   if(error!=null){message(error);return false;}
   skin=proposedSkin;paused=!running(handle);
   releaseCardArt();
   setCompact(handle,getPreferences(0).getBoolean(COMPACT_MODE+model,false));
   setKeymapLabels(handle,getPreferences(0).getBoolean(KEYMAP_LABELS+model,false));
   applyOrientationLock();
   rebuildCalculatorView();
   applySkinOrientation();
   return true;
  }
  refreshUserOverlays();
  long candidate=openSkin(next,proposedKml);
  if(candidate==0){
   if(had)message(openError());
   else dialogs.builder().setMessage(openError()).setPositiveButton("Close",(d,w)->finish()).show();
   return false;
  }
  /* Save the old calculator's live state first, while its handle is still
     open: skin switches must not discard unsaved work, and a failed save
     abandons the candidate and keeps the previous session running. */
  if(had&&!saveFor(priorModel)){close(candidate);return false;}
  /* Restore the candidate from its own state file before publishing. With a
     prior session, a restore failure abandons the candidate and the old
     calculator stays alive. On first selection preserve the original file
     until the user explicitly chooses a fresh session. */
  String nextState=statePathFor(next);
  boolean restored=true,stateFile=new File(nextState).isFile();
  byte[] candidateBytes=stateFile?fingerprint(new File(nextState)):null;
  if(stateFile)
   restored=state(candidate,nextState,false);
  String notice=stateFile&&restored?stateNotice():"";
  if(!restored){
   close(candidate);
   if(had)restoreFailed(new File(nextState));
   else dialogs.builder().setTitle("Cannot restore "+calculatorName(next))
    .setMessage("Check the saved file and its modules, then retry. Starting fresh keeps a backup of the original session, which Open state… in the menu can open.")
    .setNegativeButton("Close",(d,w)->finish()).setNeutralButton("Retry",(d,w)->recreate())
    .setPositiveButton("Start fresh",(d,w)->{
     try{
      File backup=StateBackups.ofStartFresh(getFilesDir(),next);
      java.nio.file.Files.move(new File(nextState).toPath(),backup.toPath(),java.nio.file.StandardCopyOption.REPLACE_EXISTING);
      android.content.SharedPreferences.Editor e=getPreferences(0).edit();clearStamp(e);e.commit();
      recreate();
     }catch(IOException ex){startupError(ex);}
    }).setCancelable(false).show();
   return false;
  }
  // Restore the file on the candidate. A window must never follow an intermediate
  // calculator without the modules that the incoming state supplies.
  File backup=null;
  if(incoming!=null){
   if(stateFile){
    try{backup=StateBackups.ofOpenState(getFilesDir(),next);}
    catch(IOException ex){close(candidate);message(ex.getMessage());return false;}
    if(!state(candidate,backup.getPath(),true)){
     backup.delete();close(candidate);message("Cannot keep the state of the "+calculatorName(next)+".");return false;
    }
   }
   if(!state(candidate,incoming.getPath(),false)){
    if(backup!=null)backup.delete();
    close(candidate);restoreFailed();return false;
   }
   notice=stateNotice();
  }
  // The tape belongs to the model and survives restoring calculator state or changing modules.
  unreadPaper=!paperFile(candidate,paperPath(next),false);
  if(unreadPaper){
   emptyPaperRevision=paperRevision(candidate);
   paperNotice("Cannot restore printer paper. The previous paper file is kept.");
  }
  long previous=handle;
  if(had){
   saveNote(priorModel).delete();
   hideVirtualKeyboard();   /* it typed on the HP-75C; no other calculator has the command that closes it */
  }
  model=next;skin=proposedSkin;handle=candidate;
  lastAuto=candidateBytes;
  if(had&&resumed)prepareSaveNote();
  previousToolModel=toolModel();
  applyBeepPreference();
  audioOpen();
  setSpeed(handle,savedSpeed(next));
  holdsSaved=stateFile;openedState=null;
  if(had)paused=incoming!=null&&!running(handle);
  if(paused)pause(handle,true);
  getPreferences(0).edit().putString("model",model).apply();
  setCompact(handle,getPreferences(0).getBoolean(COMPACT_MODE+model,false));   /* before the lock sizes the face */
  setKeymapLabels(handle,getPreferences(0).getBoolean(KEYMAP_LABELS+model,false));
  applyOrientationLock();
  for(char o:new char[]{'L','P'})
   if(getPreferences(0).getBoolean(MAGNIFY_DISPLAY+model+"/"+o,false))setMagnifyOrientation(handle,o,true);
  if(incoming!=null)stateOpened(contents(incoming),backup,source);
  if(had){
   followCalculator();
   close(previous);
  }else rebuildCalculatorView();
  applySkinOrientation();
  showStateNotice(notice);
  recentCalculator(model);
  return true;
 }
 void restoreFailed(){
  message(RESTORE_FAILED);
 }
 private static final String RESTORE_FAILED="Cannot restore state. Check the file and module configuration.";
 /** A state this app keeps for itself has no other way out: it can be saved as a file. */
 private void restoreFailed(File file){
  if(!file.getPath().startsWith(getFilesDir().getPath()+"/")){restoreFailed();return;}
  getPreferences(0).edit().putBoolean(refusedKey(file),true).commit();
  dialogs.builder().setMessage(RESTORE_FAILED).setPositiveButton("OK",null)
   .setNeutralButton("Save it as a file…",(d,w)->{
    try{
     java.nio.file.Files.copy(file.toPath(),new File(getCacheDir(),STATE_EXPORT).toPath(),java.nio.file.StandardCopyOption.REPLACE_EXISTING);
     exportState(file.getName());
    }catch(IOException ex){message("Cannot save state.");}
   }).show();
 }
 /** Asks where STATE_EXPORT goes (statePicked). */
 private void exportState(String name){
  startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,name),REQUEST_SAVE_STATE);
 }
 String lastStateNotice;
 /** Report restore adaptations from np_state_notice on the active calculator. */
 void showStateNotice(String notice){
  if(notice==null||notice.isEmpty())return;
  lastStateNotice=notice;
  dialogs.builder().setTitle("Saved state adapted").setMessage(notice).setPositiveButton("OK",null).show();
 }
 private static boolean showing(AlertDialog dialog){return dialog!=null&&dialog.isShowing();}
 /** Called on the UI thread once the new session is ready, including a restore
  *  on the same handle. Keep the window choices, never their views or callbacks. */
 private void followCalculator(){
  int pane=sidePane==null?0:sidePane.tool();
  boolean registers=showing(registerEditor.dialog);
  boolean memory=programMemory.modelChanged();
  boolean library=programLibrary.modelChanged();
  boolean cards=showing(cardLibrary.pacDialog)||showing(cardLibrary.cardDialog);
  boolean ports=showing(modules.dialog);
  boolean paper=showing(paperDialog);
  boolean settings=settingsScreen!=null&&settingsScreen.isShowing();
  Runnable device=showing(deviceDialog)?deviceTool:null;
  closeSessionDialogs();
  expiredPickers.addAll(pendingPickers);
  registerEditor.close();
  registerEditor=new RegisterEditor(this,null);
  if(nutRam!=null)nutRam.discard();
  stackValues=null;nutRam=null;debugPaneScreen=null;
  programDebugger=paneProgramDebugger=null;
  cardLibrary.modulesChanged();
  if(pane!=0){
   hasBack=hasBackContent();
   if(pageTool(pane)==null)getPreferences(0).edit().putBoolean(SIDE_PANE,false).apply();
   else sidePaneSelected(pane);
  }
  rebuildCalculatorView();
  invalidateOptionsMenu();
  if(registers)registerEditor.show();
  if(memory&&pageTool(PANE_PROGRAMS)!=null)programMemory.show();
  if(library&&pageTool(PANE_LIBRARY)!=null)programLibrary.show();
  if(cards&&pageTool(PANE_CARDS)!=null)cardLibrary.showPacs();
  if(ports&&pageTool(PANE_MODULES)!=null)modules.show();
  if(paper&&pageTool(PANE_PRINTER)!=null)showPaper(true);
  if(device!=null&&(capabilities(handle)&CAP_HP75)!=0)device.run();
  if(settings)showSettings();
 }
 private void rebuildCalculatorView(){
 splitterDragging=false;   /* a drag cannot outlive the calculator view it resized */
  setTitle(adaptiveLabel(skin)?"Nonpareil+ — "+skinTitle(model,skin):
   "Nonpareil+ — "+calculatorName(model)+(skin.equals("natural")?"":" ("+skinTitle(model,skin)+")"));
  view=new Calculator();hasBack=hasBackContent();iconPending=true;pagerBackZoom=null;
  pager=new ToolPager();
  toolPage=new FrameLayout(this);bindPageInsets(toolPage);pagerPrinter=null;
  pager.addView(view,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  backView=backPage(false);debugView=debugPage();
  pager.addView(backView,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  pager.addView(debugView,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  pager.addView(toolPage,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  // No title bar: one menu, the left drawer (an
  // edge swipe from the left, or the three-dot button at the upper left).
  // The calculator and the side pane share a wide window;
  // closed, the pane is gone and the pager fills the window as before.
  split=new LinearLayout(this);split.setOrientation(LinearLayout.HORIZONTAL);
  splitter();printerPane=null;
  sidePane=new SidePane(this,sidePaneTools());
  arrangeSplit();
  FrameLayout root=new FrameLayout(this);
  root.addView(split,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  menuButton=menuButton();
  root.addView(menuButton,new FrameLayout.LayoutParams(dp(48),dp(48),Gravity.TOP|Gravity.START));
  applyMenuLinkVisibility();   /* The overflow link can be hidden */
  drawer=new MenuDrawer();
  root.addView(drawer,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  root.setOnApplyWindowInsetsListener((v,insets)->{
   FrameLayout.LayoutParams lp=(FrameLayout.LayoutParams)menuButton.getLayoutParams();
   lp.topMargin=insets.getSystemWindowInsetTop()+dp(5);lp.leftMargin=insets.getSystemWindowInsetLeft();menuButton.setLayoutParams(lp);
   drawer.inset(insets.getSystemWindowInsetTop(),insets.getSystemWindowInsetBottom(),insets.getSystemWindowInsetLeft());
   if(Build.VERSION.SDK_INT>=29)systemEdge=insets.getSystemGestureInsets().left;   /* 0 with navigation buttons */
   return insets;
  });
  if(Build.VERSION.SDK_INT>=29)root.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->{
   // Keep a band of the left edge for the drawer under gesture navigation
   // (the system grants at most 200 dp per edge).
   int band=Math.min(b-t,dp(200)),top=Math.max(0,Math.min(b-t-band,(b-t)*3/5-band/2));   /* about where a thumb is */
   v.setSystemGestureExclusionRects(Collections.singletonList(new Rect(0,top,edgeWidth(),top+band)));
  });
  faceProgress=new ProgressBar(this);faceProgress.setIndeterminate(true);faceProgress.setVisibility(View.GONE);
  faceProgress.setContentDescription("Preparing the faceplate");
  root.addView(faceProgress,new FrameLayout.LayoutParams(dp(56),dp(56),Gravity.CENTER));
  setContentView(root);
  applySidePane();
  showPage(page);
  backHint(root);
 }
/** The side pane is offered on every device now
 *  (fresh installs keep it off; the remembered choice survives). Whether the
 *  current layout can hold the calculator and a pane beside each other no
 *  longer gates the menu — the splitter's bounds (sidePaneWidth()) keep both
 *  sides usable on small windows too, so the answer never depends on the
 *  device, only on the window, and rotation and foldables reflow it. */
/** The pane's share of the window. The default follows
 *  the orientation matrix — a portrait-faced calculator is narrow, so it
 *  gets a wide pane beside it; a landscape-faced calculator is wide, so the
 *  pane stays narrow. In landscape on the device, portrait calculators keep
 *  portrait mode with their default proportions and lots of room for the
 *  pane; landscape calculators follow the existing sizing (squished, smaller
 *  pane). Dragging the splitter remembers the share per device orientation
 *  and calculator face orientation, so an explicit choice survives rotation.
 *  Bounded: the pane never takes more than the calculator's share of a
 *  usable window, and the calculator keeps a workable minimum. */
static final String SIDE_PANE_SHARE="side-pane-share/";
float sidePaneShareDefault(){
 boolean land=getResources().getConfiguration().orientation==android.content.res.Configuration.ORIENTATION_LANDSCAPE;
 if(land)return faceOrientation()=='P'?0.62f:0.30f;
 return 0.45f;
}
String sidePaneShareKey(){
 boolean land=getResources().getConfiguration().orientation==android.content.res.Configuration.ORIENTATION_LANDSCAPE;
 return SIDE_PANE_SHARE+(land?"L":"P")+faceOrientation();
}
float sidePaneShare(){return getPreferences(0).getFloat(sidePaneShareKey(),sidePaneShareDefault());}
/** Clamp a dragged share so both sides stay usable whatever the window. */
static final float SHARE_MIN=0.12f,SHARE_MAX=0.80f;
float clampShare(float share){return Math.max(SHARE_MIN,Math.min(SHARE_MAX,share));}
/** The pane's width for the current window: the remembered (or default)
 *  share of the window, clamped so the pane and the calculator each keep a
 *  workable minimum even on a phone-sized window. */
int sidePaneWidth(){
 int w=getResources().getDisplayMetrics().widthPixels;
 return boundSidePaneWidth(w,Math.round(w*sidePaneShare()));
}
private int boundSidePaneWidth(int width,int requested){
 int available=Math.max(0,width-dp(10)); // splitter takes its own width
 int paneMin=Math.min(dp(180),Math.round(available*.30f));
 int calcMin=Math.min(dp(240),Math.round(available*.52f));
 int shareWidth=Math.round(width*clampShare(requested/(float)Math.max(1,width)));
 return Math.max(paneMin,Math.min(available-calcMin,shareWidth));
}
/** The draggable splitter between the calculator and the
 *  side pane. A drag sets the pane's width live (within the same bounds
 *  sidePaneWidth() uses) and remembers the share per device and face
 *  orientation, so the defaults stay untouched until the user drags. The
 *  calculator pager keeps its weight, so it absorbs the rest. */
float splitterDownX;int splitterDownWidth;
/** Which side the pane takes. The calculator, the splitter and the pane sit in
 *  that order, or the reverse; the pane keeps its width and its tab and insets follow the side. */
boolean sidePaneLeft(){return getPreferences(0).getBoolean(SIDE_PANE_LEFT,false);}
void arrangeSplit(){
 boolean left=sidePaneLeft();
 int width=sidePane.getLayoutParams()!=null?sidePane.getLayoutParams().width:sidePaneWidth();
 split.removeAllViews();
 LinearLayout.LayoutParams calc=new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.MATCH_PARENT,1f),
  bar=new LinearLayout.LayoutParams(dp(10),LinearLayout.LayoutParams.MATCH_PARENT),
  pane=new LinearLayout.LayoutParams(width,LinearLayout.LayoutParams.MATCH_PARENT);
 if(left){split.addView(sidePane,pane);split.addView(splitterBar,bar);split.addView(pager,calc);}
 else{split.addView(pager,calc);split.addView(splitterBar,bar);split.addView(sidePane,pane);}
 sidePane.side(left,dp(48));   /* the menu button sits at the upper left */
 split.requestLayout();
}
/** True from the splitter's first move that changes the pane until
 *  the finger lifts. While it is true the calculator draws the raster it had when the drag
 *  began, stretched onto the area (Calculator.onDraw), instead of laying the face out again
 *  for every pixel of the drag; the lift sharpens it at the settled size. */
boolean splitterDragging;
View splitter(){
 final View bar=splitterBar=new View(this);
 bar.setBackgroundColor(Color.rgb(68,76,84));
 bar.setContentDescription("Side pane splitter");
 bar.setOnTouchListener((v,event)->{
  if(sidePane==null||!sidePaneOpen())return false;
  LinearLayout.LayoutParams lp=(LinearLayout.LayoutParams)sidePane.getLayoutParams();
  switch(event.getActionMasked()){
   case MotionEvent.ACTION_DOWN:
    splitterDownX=event.getRawX();splitterDownWidth=lp.width;
    v.getParent().requestDisallowInterceptTouchEvent(true);return true;
   case MotionEvent.ACTION_MOVE:{
    int w=getResources().getDisplayMetrics().widthPixels;
    float dx=event.getRawX()-splitterDownX;
    int pane=boundSidePaneWidth(w,splitterDownWidth+Math.round(sidePaneLeft()?dx:-dx));
    if(pane!=lp.width){
     splitterDragging=true;
     lp.width=pane;sidePane.setLayoutParams(lp);
     getPreferences(0).edit().putFloat(sidePaneShareKey(),clampShare(pane/(float)w)).apply();
    }
    return true;}
   case MotionEvent.ACTION_UP:case MotionEvent.ACTION_CANCEL:
    splitterDragging=false;if(view!=null)view.invalidate();   // the settled size
    return true;
  }
  return false;
 });
 return bar;
}
 boolean sidePaneOpen(){return sidePane!=null&&sidePane.open();}
 /** Open or close the pane per the remembered choice and the room the
  *  window has now. Opening it brings the calculator page back beside the
  *  pane; closing it leaves the pager where it is. */
 void applySidePane(){
  if(sidePane==null)return;
  if(getPreferences(0).getBoolean(SIDE_PANE,false)){
   sidePane.open(getPreferences(0).getInt(SIDE_PANE_TOOL,0));
   if(page!=0)showPage(0);   /* the calculator stays beside the pane */
   else pager.finishSlide();
  }else{sidePane.close();splitterDragging=false;}   /* a drag ends with its pane */
  if(splitterBar!=null)splitterBar.setVisibility(sidePaneOpen()?View.VISIBLE:View.GONE);
 }
 /** The tools the side pane can show beside the calculator. */
 ArrayList<SidePane.Tool> sidePaneTools(){
  ArrayList<SidePane.Tool> tools=new ArrayList<>();
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_BACK;}
   public String label(){return "Back label";}
   public boolean available(){return hasBack;}
   public View content(boolean pane){return pane?backPage(true):backView;}
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_PRINTER;}
   public String label(){return "Printer";}
   public boolean available(){return (capabilities(handle)&CAP_PRINTER)!=0;}
   public View content(boolean pane){
    PrinterPane printer=new PrinterPane();
    if(pane)printerPane=printer;
    return printer;
   }
  });
  /* HP-41 Modules is a pane tool and a swipe page, before Stack and registers. */
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_MODULES;}
   public String label(){return "HP-41 modules";}
   public boolean available(){return (capabilities(handle)&1)!=0;}
   public View content(boolean pane){return modules.content(pane);}
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_WAND;}
   public String label(){return "Wand";}
   public boolean available(){return (capabilities(handle)&CAP_WAND)!=0;}
   public View content(boolean pane){return wandPanel=new WandPanel(MainActivity.this,pane);}
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_PROGRAMS;}
   public String label(){return "Program memory";}
   public boolean available(){return progmemSupported(handle);}
   public View content(boolean pane){return programMemory.paneContent();}
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_STACK;}
   public String label(){return "Stack and registers";}
   public boolean available(){return true;}
   public View content(boolean pane){
    if(stackValues==null||!stackValues.hasEdits())stackValues=new StackRegisters(MainActivity.this);
    else if(stackValues.getParent() instanceof ViewGroup)((ViewGroup)stackValues.getParent()).removeView(stackValues);
    refreshStack();
    return stackValues;
   }
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_CARDS;}
   public String label(){return "Card library";}
   public boolean available(){return cardLibraryAvailable();}
   public View content(boolean pane){return cardLibrary.paneContent();}
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_LIBRARY;}
   public String label(){return "Program library";}
   public boolean available(){return (capabilities(handle)&512)!=0&&programLibrary.available();}
   public View content(boolean pane){return programLibrary.paneContent();}
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_PROGRAM_DEBUGGER;}
   public String label(){return "Program debugger";}
   public boolean available(){return handle!=0 && debugProgramSupported(handle);}
   public View content(boolean pane){
    DebuggerListing listing=pane?paneProgramDebugger:programDebugger;
    if(listing==null||!listing.hasEdits())listing=new DebuggerListing(MainActivity.this,true);
    else if(listing.getParent() instanceof ViewGroup)((ViewGroup)listing.getParent()).removeView(listing);
    if(pane)paneProgramDebugger=listing;else programDebugger=listing;
    listing.refresh(handle);return listing;
   }
  });
  /* The Nut RAM Editor, on the 41 series and the Voyagers;
     Just before the Internal debugger, in the side pane
     and the swipe pages. */
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_NUT_RAM;}
   public String label(){return "Nut RAM editor";}
   public boolean available(){return (capabilities(handle)&CAP_NUT_RAM)!=0;}
   public View content(boolean pane){
    if(nutRam==null||!nutRam.hasEdits())nutRam=new NutRamEditor(MainActivity.this);
    refreshNutRam();
    return nutRam;
   }
  });
  tools.add(new SidePane.Tool(){
   public int id(){return PANE_DEBUGGER;}
   public String label(){return "Internal debugger";}
   public boolean available(){return true;}
   public View content(boolean pane){
    if(!pane)return debugView;
    if(debugPaneScreen!=null&&debugPaneScreen.hasEdits()){
     View root=debugPaneScreen.root;
     if(root.getParent() instanceof ViewGroup)((ViewGroup)root.getParent()).removeView(root);
     return root;
    }
    debugPaneScreen=new DebugScreen(true);return debugPaneScreen.build();
   }
  });
  return tools;
 }
 /** With the pane open on a wide window, a tool's menu item shows
  *  it beside the calculator; the full-screen pages and dialogs stay the
  *  handset presentation. False when the pane is closed or the tool does not
  *  apply, so the caller falls back to the original item behavior. */
 boolean paneRoute(int tool){
  if(!sidePaneOpen())return false;
  for(SidePane.Tool t:sidePane.tools)if(t.id()==tool){
   if(!t.available())return false;
   sidePane.open(tool);sidePaneSelected(tool);
   return true;
  }
  return false;
 }
 void sidePaneSelected(int tool){getPreferences(0).edit().putInt(SIDE_PANE_TOOL,tool).apply();}
 static final String BACK_HINT="hint/back-faceplate";
 /** Hint view while shown, for tests. */
 TextView backHintView;
 /** The back faceplate is a sideways swipe away (and
  *  View > Back faceplate). The first time a calculator with a back is shown,
  *  say so once, in a pill near the bottom that takes no touches (keys under
  *  it still work) and fades out after a few seconds. */
 private void backHint(FrameLayout root){
  backHintView=null;
  if(!hasBack||page!=0||getPreferences(0).getBoolean(BACK_HINT,false))return;
  getPreferences(0).edit().putBoolean(BACK_HINT,true).apply();
  TextView hint=new TextView(this);
  hint.setText("Swipe sideways to see the back label\n(or View \u203a Back label)");
  hint.setGravity(Gravity.CENTER);hint.setTextColor(Color.WHITE);hint.setTextSize(14);
  android.graphics.drawable.GradientDrawable pill=new android.graphics.drawable.GradientDrawable();
  pill.setColor(Color.argb(200,32,32,32));pill.setCornerRadius(dp(18));hint.setBackground(pill);
  hint.setPadding(dp(16),dp(8),dp(16),dp(8));
  hint.setClickable(false);hint.setFocusable(false);hint.setLongClickable(false);
  FrameLayout.LayoutParams lp=new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT,FrameLayout.LayoutParams.WRAP_CONTENT,Gravity.BOTTOM|Gravity.CENTER_HORIZONTAL);
  lp.bottomMargin=dp(24);
  root.addView(hint,lp);
  hint.setOnApplyWindowInsetsListener((v,insets)->{FrameLayout.LayoutParams l=(FrameLayout.LayoutParams)v.getLayoutParams();l.bottomMargin=insets.getSystemWindowInsetBottom()+dp(24);v.setLayoutParams(l);return insets;});
  backHintView=hint;
  hint.announceForAccessibility("Swipe sideways to see the back label, or choose View, Back label.");
  hint.postDelayed(()->hint.animate().alpha(0f).setDuration(600).withEndAction(()->{if(hint.getParent()!=null)((android.view.ViewGroup)hint.getParent()).removeView(hint);if(backHintView==hint)backHintView=null;}).start(),6000);
 }
/** Header of the menu drawer: "Nonpareil+ - HP-16C". */
String menuTitle(){return "Nonpareil+ - "+calculatorName(model);}
String menuSubtitle(){return adaptiveLabel(skin)?skinTitle(model,skin):"Skin: "+skinTitle(model,skin);}
int dp(float value){return Math.round(value*getResources().getDisplayMetrics().density);}
/** Where a swipe may start to open the menu: the strip Android's Back gesture
 *  reaches (its inset, at least 32 dp) and, on the unzoomed calculator, 24 dp
 *  more, where it does not. */
int edgeWidth(){
 int narrow=Math.max(dp(32),systemEdge);
 return page==0&&view!=null&&view.zoom<=1.01f&&!view.pinching?Math.max(dp(56),systemEdge+dp(24)):narrow;
}
MenuDrawer drawer;
/** The optional side-by-side pane on a window
 * wide and tall enough to hold the calculator and a tool beside each other.
 * The choice and the shown tool are remembered; the pane is offered only
 * while the current layout has the room (rotation and foldables reflow it). */
static final String SIDE_PANE="side-pane",SIDE_PANE_TOOL="side-pane-tool",SIDE_PANE_LEFT="side-pane-left";
/** The side pane's tools, stable ids for the remembered choice and tests. */
static final int PANE_BACK=1,PANE_DEBUGGER=2,PANE_CARDS=4,PANE_LIBRARY=5,PANE_PROGRAMS=6,PANE_PRINTER=7,PANE_MODULES=8,PANE_STACK=9,PANE_PROGRAM_DEBUGGER=10,PANE_NUT_RAM=11;
static final int CAP_NUT_RAM=16384; // native/app.h NP_CAP_NUT_RAM
static final int CAP_HP75=32768; // native/app.h NP_CAP_HP75
DebuggerListing programDebugger, paneProgramDebugger;
static final int CAP_PRINTER=4;   // native/app.h NP_CAP_PRINTER
static final int CAP_PRINTER_82143A=32;   // native/app.h NP_CAP_PRINTER82143
static final int MENU_SIDE_PANE=66,MENU_PROGRAM_MEMORY=67,MENU_ROTATE_ORIENTATION=68,MENU_MAGNIFY_DISPLAY=69,MENU_FACTORY_RESET=70,MENU_PASTE_X=71,MENU_LP_NO_SLEEP=93,MENU_LP_GUISE=94,MENU_SIDE_PANE_LEFT=121;
SidePane sidePane;
PrinterPane printerPane;
long printerRefreshLast,stackRefreshLast;
StackRegisters stackValues;
private void refreshStack(){
 if(stackValues==null)return;
 stackValues.refresh(handle);
}
long nutRamRefreshLast;
NutRamEditor nutRam;
private void refreshNutRam(){
 if(nutRam==null)return;
 nutRam.refresh(handle);
}

/** The printer paper as its own view (menu item 9, the Printer page and the
 *  pane tool): the whole roll laid out for scrolling and drawn from tiles
 *  that are each rasterized once and kept (PaperView).
 * The visible band used to be rasterized again, into a new bitmap,
 *  every few frames of a scroll. The view opens on the newest output and
 *  follows it while lines arrive, until the user scrolls up; back at the
 *  bottom of the roll, it follows again. */
private AlertDialog paperDialog,deviceDialog;
private Runnable deviceTool;
private void showPaper(boolean following){
 PrinterPane printer=new PrinterPane();
 if(!following&&printer.empty.getVisibility()==View.VISIBLE){message("No printer output yet.");return;}
 paperDialog=dialogs.builder().setTitle("Printer paper").setView(printer).setPositiveButton("Close",null)
  .setNeutralButton("Copy as Text",(dialog,which)->copyPaperText()).setNegativeButton("Save as Text…",(dialog,which)->savePaperText()).show();
}
private final class PrinterPane extends ScrollView {
 final PaperView image=new PaperView();
 final TextView empty=new TextView(MainActivity.this);
 Integer revision;
 /** Whether the newest line stays in view as the roll grows. */
 private boolean follow=true,seen;
 /** While a pointer is on the view: where the roll was when it went down. */
 private boolean touching;
 private int touchScroll;

 PrinterPane(){
  super(MainActivity.this);
  LinearLayout body=new LinearLayout(MainActivity.this);
  body.setOrientation(LinearLayout.VERTICAL);
  image.setOnClickListener(v->confirmPaperTear(this::refresh));
  image.setContentDescription("Printer paper");
  image.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
  empty.setText("No printer output yet.");
  empty.setTextColor(Color.WHITE);
  empty.setPadding(dp(12),dp(12),dp(12),dp(12));
  body.addView(empty);
  body.addView(image);
  addView(body);
  refresh();
 }

 /** The bottom of the roll is in view (within a few pixels of it). */
 private boolean atBottom(){return computeVerticalScrollOffset()+computeVerticalScrollExtent()>=computeVerticalScrollRange()-dp(12);}
 private void followBottom(){scrollTo(0,Math.max(0,computeVerticalScrollRange()-computeVerticalScrollExtent()));}

 void refresh(){
  int next=paperRevision(handle);
  if(revision!=null&&next==revision)return;
  /* Decided before the tape changes, from where the roll is now: at its
     bottom the view goes on showing the newest line; scrolled up, it stays
     where the user put it. A pointer that is down decides when it lifts. */
  if(!touching)follow=!seen||atBottom();
  seen=true;
  revision=next;
  int[] dots=paper(handle);
  image.setTape(dots,paperFontOn()&&PaperFont.available(MainActivity.this)?paperText(handle):null);
  image.setVisibility(dots.length==0?View.GONE:View.VISIBLE);
  empty.setVisibility(dots.length==0?View.VISIBLE:View.GONE);
 }

 @Override protected void onLayout(boolean changed,int l,int t,int r,int b){
  super.onLayout(changed,l,t,r,b);
  /* The view was laid out, or the roll grew: its bottom is where the view
     opens and stays while it follows. */
  if(follow&&!touching)followBottom();
 }

 @Override protected void onScrollChanged(int x,int y,int oldX,int oldY){
  super.onScrollChanged(x,y,oldX,oldY);
  /* Other tiles are in view now (PaperView.onDraw). */
  image.invalidate();
 }

 @Override public boolean dispatchTouchEvent(MotionEvent event){
  if(event.getActionMasked()==MotionEvent.ACTION_DOWN){touching=true;touchScroll=getScrollY();}
  else if(event.getActionMasked()==MotionEvent.ACTION_UP||event.getActionMasked()==MotionEvent.ACTION_CANCEL){
   touching=false;
   /* The pointer did not move the roll away from where it went down: the
      lines that arrived meanwhile are followed now. */
   if(follow&&Math.abs(getScrollY()-touchScroll)<=dp(12))followBottom();
  }
  return super.dispatchTouchEvent(event);
 }

/** The roll at the pane's width, for scrolling. Tile i is roll rows
 *  [i*10,(i+1)*10) of the tape (the blank lead line,
 *  then every line's slot of ten rows), so no tile cuts a printed line or a
 *  text cell; each is rasterized once - the dots by scalePaper, the HP
 *  printer font's ink over the cells it draws - and kept, least recently
 *  used first, until its rows of the tape change. A scroll draws the tiles
 *  in view and rasterizes only those it newly uncovers, at most a frame's
 *  worth in a frame. */
private final class PaperView extends View {
 private final Paint ink=new Paint(),paper=new Paint(),navy=new Paint();
 private int[] dots=new int[0],text;
 private final LinkedHashMap<Integer,Bitmap> tiles=new LinkedHashMap<>(16,0.75f,true);
 /** The pixels of tiles held, and how many may be. */
 private long held,budget;
 /** How long a frame may spend rasterizing tiles (about half a 60 Hz frame); one tile at least is made in a frame. */
 private static final long SLICE=8000000L;

 PaperView(){
  super(MainActivity.this);ink.setColor(Color.BLACK);paper.setColor(Color.WHITE);
  navy.setColorFilter(NAVY_ROLL_FILTER);
 }

 void setTape(int[] dots,int[] text){
  int rows=this.dots.length/PaperCells.WIDTH,grown=dots.length/PaperCells.WIDTH;
  if(text!=null)PaperCells.withoutFontCells(dots,grown,text,Color.WHITE);
  /* Printing appends lines at the bottom of the roll. When the rows the
     tiles were made from are still the tape's, they stand, all but the
     last, which holds the roll's end and may have grown; anything else -
     Clear, a full roll that scrolled, the paper font switched - remakes
     them all. */
  if(grown<rows||!PaperCells.sameStart(this.dots,dots,rows)){tiles.clear();held=0;}
  else if(rows>0){Bitmap last=tiles.remove((rows-1)/10);if(last!=null)held-=(long)last.getWidth()*last.getHeight();}
  this.dots=dots;this.text=text;
  requestLayout();invalidate();
 }

 @Override protected void onMeasure(int widthSpec,int heightSpec){
  int width=MeasureSpec.getSize(widthSpec);
  int rows=dots.length/PaperCells.WIDTH;
  setMeasuredDimension(width,(int)Math.round(rows*(double)width/PaperCells.WIDTH));
 }

 @Override protected void onSizeChanged(int width,int height,int oldWidth,int oldHeight){
  super.onSizeChanged(width,height,oldWidth,oldHeight);
  if(width==oldWidth)return;
  tiles.clear();held=0;
  /* A quarter of the heap at most, and never more than 64 MiB, of tiles. */
  budget=Math.min(64L<<20,Runtime.getRuntime().maxMemory()/4)/4;
 }

 @Override protected void onDraw(Canvas canvas){
  int width=getWidth();
  if(width==0||getHeight()==0||dots.length==0)return;
  /* This view is as tall as the roll and the ScrollView scrolls it: the
     roll's rows in the pane's viewport, in this view's coordinates, are the
     ones whose tiles are drawn, each at its place on the roll. A fast fling
     uncovers more lines in a frame than a frame may spend rasterizing:
     those stay blank paper for the frames that follow, so no frame grows
     with the speed of the scroll. */
  int top=Math.max(0,PrinterPane.this.getScrollY()-getTop()),bottom=top+PrinterPane.this.getHeight();
  double tilePx=10*width/(double)PaperCells.WIDTH;
  long started=System.nanoTime();
  boolean later=false;
  Paint tint=bluePrintColor()?navy:null;
  for(int i=(int)Math.floor(top/tilePx),last=(int)Math.floor(Math.max(top,bottom-1)/tilePx);i<=last;i++){
   int y=(int)Math.round(i*tilePx),under=Math.min(getHeight(),(int)Math.round((i+1)*tilePx));
   Bitmap tile=tiles.get(i);
   if(tile==null&&(later||System.nanoTime()-started>=SLICE)){
    canvas.drawRect(0,y,width,under,paper);
    later=true;
    continue;
   }
   if(tile==null)tile=tile(i);
   if(tile!=null)canvas.drawBitmap(tile,0,y,tint);
  }
  if(later)postInvalidateOnAnimation();
 }

 /** Tile i, rasterized now unless it is in the cache; null off the roll. */
 private Bitmap tile(int i){
  Bitmap tile=tiles.get(i);
  if(tile!=null)return tile;
  int width=getWidth();
  double tilePx=10*width/(double)PaperCells.WIDTH;
  int top=(int)Math.round(i*tilePx),bottom=Math.min(getHeight(),(int)Math.round((i+1)*tilePx));
  if(bottom<=top)return null;
  tile=Bitmap.createBitmap(width,bottom-top,Bitmap.Config.ARGB_8888);
  if(!scalePaper(dots,top,tile)){tile.recycle();return null;}
  if(text!=null){
   /* The roll row the tile starts at. Two pixels more than the tile keep
      its line's cells whole for their density match (PaperFont.density);
      those rows are not drawn. The font is supersampled as a raster of the
      whole viewport with a line's margin and 128 px more above and below
      was, so a line of it costs and looks as the band the tiles replace
      did. */
   double pitch=width/(double)PaperCells.WIDTH;
   int margin=(int)Math.ceil(10*pitch);
   Bitmap layer=PaperFont.band(MainActivity.this,text,width,bottom-top+2,(float)pitch,(float)pitch,i*10,
                               PaperFont.samples(width,PrinterPane.this.getHeight()+2*(margin+128)));
   if(layer!=null){
    new Canvas(tile).drawBitmap(layer,new Rect(0,0,width,bottom-top),new Rect(0,0,width,bottom-top),ink);
    layer.recycle();
   }
  }
  tiles.put(i,tile);
  held+=(long)width*(bottom-top);
  for(Iterator<Map.Entry<Integer,Bitmap>> it=tiles.entrySet().iterator();held>budget&&tiles.size()>1&&it.hasNext();){
   Bitmap old=it.next().getValue();it.remove();held-=(long)old.getWidth()*old.getHeight();
  }
  return tile;
 }
 }
}
/** Haptic feedback on key presses, off by default
 *  (View > Haptic feedback on keys). A short click on each key the touch
 *  lands on, through the vibrator (so it does not depend on the view's
 *  haptic setting), as Emu71Android vibrates on a key touch. */
static final String HAPTIC="haptic";
static final String LP_NO_SLEEP="panamatik-no-sleep",LP_GUISE="panamatik-show-keys";
/** Settings, "Clock from the device", one for the HP-41 and the HP-75: an HP-41 takes the device's
 *  time and date at a cold start or when a Time module is plugged in, an HP-75 at a cold start. On
 *  unless cleared. Until it is stored, the two earlier choices decide: off if either was turned off. */
static final String HOST_CLOCK="host-clock",HP41_HOST_CLOCK="hp41-host-clock",HP75_HOST_CLOCK="hp75-host-clock";
static final int MENU_HOST_CLOCK=101,MENU_HP41_FONT=120;
static boolean hostClock(android.content.SharedPreferences p){
 if(!p.contains(HOST_CLOCK))
  p.edit().putBoolean(HOST_CLOCK,p.getBoolean(HP41_HOST_CLOCK,true)&&p.getBoolean(HP75_HOST_CLOCK,true)).apply();
 return p.getBoolean(HOST_CLOCK,true);
}
 static final String HP41_DISPLAY_FONT="hp41-display-font";
static final String HP75_SCREEN_FONT="hp75-screen-font";
/** View > Full screen hides the status and navigation
 *  bars (immersive: a swipe from an edge shows them briefly), remembered
 *  like the other view settings. */
static final String FULL_SCREEN="full-screen";
/** View > Hide overflow menu link hides the three-dot
 * button at the upper left, leaving the edge swipe from the left as the way
 * in; the setting is reversible there, and remembered. */
static final String HIDE_MENU_LINK="hide-menu-link";
static final String DISABLE_PINCH_ZOOM="disable-pinch-zoom";
boolean pinchZoomDisabled(){return getPreferences(0).getBoolean(DISABLE_PINCH_ZOOM,false);}
boolean menuLinkHidden(){return getPreferences(0).getBoolean(HIDE_MENU_LINK,false);}
/** Show or hide the overflow link per the preference. */
void applyMenuLinkVisibility(){if(menuButton!=null)menuButton.setVisibility(menuLinkHidden()?View.GONE:View.VISIBLE);}
/** Full screen hides both system bars and an edge swipe shows them transiently.
 *  Older Android versions use the theme's dark bar colors.
 *  Reapplied on focus: Android clears the immersive flags whenever the
 *  window loses focus (a dialog, the notification shade). */
void applySystemBars(){
 Window window=getWindow();if(window==null)return;
 if(window.peekDecorView()==null)return;   // onCreate runs this before any content view: getInsetsController() then throws (Android 15); the focus and setContentView paths apply it
 boolean full=getPreferences(0).getBoolean(FULL_SCREEN,false);
 if(Build.VERSION.SDK_INT>=30){
  window.setDecorFitsSystemWindows(!full);
  android.view.WindowInsetsController bars=window.getInsetsController();
  if(bars!=null){
   updateBarIcons();
   int both=WindowInsets.Type.statusBars()|WindowInsets.Type.navigationBars();
   if(full){
    bars.hide(both);
    bars.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
   }else bars.show(both);
  }
 }else{
  View decor=window.getDecorView();
  int flags=full?View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY|View.SYSTEM_UI_FLAG_FULLSCREEN|View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
   |View.SYSTEM_UI_FLAG_LAYOUT_STABLE|View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN|View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION:0;
  if(decor.getSystemUiVisibility()!=flags)decor.setSystemUiVisibility(flags);
 }
}
/** On edge-to-edge Android the icons are drawn over the current page. */
private void updateBarIcons(){
 if(Build.VERSION.SDK_INT<35)return;
 android.view.WindowInsetsController bars=getWindow().getInsetsController();
 if(bars==null)return;
 boolean light=(getResources().getConfiguration().uiMode&android.content.res.Configuration.UI_MODE_NIGHT_MASK)
   !=android.content.res.Configuration.UI_MODE_NIGHT_YES&&page!=PANE_DEBUGGER;
 int mask=android.view.WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
   |android.view.WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
 bars.setSystemBarsAppearance(light?mask:0,mask);
}
/** Haptic clicks given, for tests. */
int hapticCount;
void keyHaptic(View source){
 if(!getPreferences(0).getBoolean(HAPTIC,false))return;
 hapticCount++;
 android.os.Vibrator v=(android.os.Vibrator)getSystemService(VIBRATOR_SERVICE);
 if(v==null||!v.hasVibrator()){if(source!=null)source.performHapticFeedback(android.view.HapticFeedbackConstants.KEYBOARD_TAP);return;}
 if(Build.VERSION.SDK_INT>=29)v.vibrate(android.os.VibrationEffect.createPredefined(android.os.VibrationEffect.EFFECT_CLICK));
 else v.vibrate(android.os.VibrationEffect.createOneShot(20,android.os.VibrationEffect.DEFAULT_AMPLITUDE));
}
/** Launcher shortcuts. Long-pressing the app icon offers
 *  the recent calculators (dynamic shortcuts, newest first), and Calculator >
 *  Add to home screen pins the current one. A shortcut starts this Activity
 *  with EXTRA_MODEL; a running one switches to that calculator (onNewIntent). */
static final String EXTRA_MODEL="org.nonpareil.plus.MODEL",RECENT="recent";
/** A face snapshot is due for the current calculator's shortcut icon. */
boolean iconPending;
Intent calculatorIntent(String m){
 return new Intent(Intent.ACTION_VIEW,null,this,MainActivity.class).putExtra(EXTRA_MODEL,m)
  .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP|Intent.FLAG_ACTIVITY_SINGLE_TOP);
}
static String shortcutId(String m){return "calculator-"+m;}
static boolean numericModelTitle(String title){
 return !title.isEmpty() && title.charAt(0)>='0' && title.charAt(0)<='9';
}
static String modelTitle(String title){return numericModelTitle(title)?"HP-"+title:title;}
/** The Choose calculator… listing shows the models as HP
 *  printed them ("15C", "41CV" — every model of this period used capitals
 *  only), not the lowercase folder ids. */
static String calculatorName(String id){return modelTitle(numericModelTitle(id)?id.toUpperCase(Locale.ROOT):id);}
/** The Choose calculator… list shows the shared catalog's
 *  descriptive names, as the Web dropdown does ("15C Programmable Scientific
 *  Calculator (Voyager)"): the catalog's title plus the capitalized
 *  platform family, falling back to the printed model name when a model
 *  has no catalog entry. Selection stays by the stable model id. */
JSONObject modelCatalog;
JSONObject modelCatalog(){
 if(modelCatalog==null){
  try{
   java.io.File f=new File(getFilesDir(),"models.json");
   java.io.ByteArrayOutputStream out=new java.io.ByteArrayOutputStream();
   try(java.io.InputStream in=new java.io.FileInputStream(f)){
    byte[] b=new byte[8192];for(int n;(n=in.read(b))>0;)out.write(b,0,n);
   }
   modelCatalog=new JSONObject(out.toString("UTF-8"));
  }catch(Exception ex){modelCatalog=new JSONObject();}
 }
 return modelCatalog;
}
JSONObject catalogEntry(String id){
 JSONArray entries=modelCatalog().optJSONArray("models");
 if(entries!=null)for(int i=0;i<entries.length();i++){
  JSONObject entry=entries.optJSONObject(i);
  if(entry!=null&&id.equals(entry.optString("id")))return entry;
 }
 return null;
}
String catalogLabel(String id){
 JSONObject entry=catalogEntry(id);
 if(entry==null)return calculatorName(id);
 String title=entry.optString("title","");
 if(title.isEmpty())return calculatorName(id);
 String family=entry.optString("platform","");
 if(!family.isEmpty())family=family.substring(0,1).toUpperCase(Locale.ROOT)+family.substring(1);
 return modelTitle(title)+(family.isEmpty()?"":" ("+family+")");
}
/** The listing names for every installed model, in listing order. */
String[] displayModels(){String[] names=new String[models.length];for(int i=0;i<models.length;i++)names[i]=catalogLabel(models[i]);return names;}
File shortcutIconFile(String m){return new File(getFilesDir(),"shortcut-icons/"+m+".png");}
/** The shortcut icon: the calculator's face centred in the adaptive icon's
 * safe zone, or the app icon until it has been shown. The
 * face is the model's default orientation (np_standard_orientation), not
 * whichever orientation the window happens to be in when the snapshot falls
 * due — a landscape calculator's icon is its landscape face. */
android.graphics.drawable.Icon shortcutIcon(String m){
 File f=shortcutIconFile(m);
 Bitmap b=f.isFile()?BitmapFactory.decodeFile(f.getPath()):null;
 return b!=null?android.graphics.drawable.Icon.createWithAdaptiveBitmap(b):android.graphics.drawable.Icon.createWithResource(this,R.mipmap.ic_launcher);
}
/** The model's face in its standard orientation: the live bitmap
 * when it already is, else the standard face's faceplate painted at icon size
 * (the live face is no longer laid out twice more for the icon). */
Bitmap standardOrientationFace(Bitmap live){
 if(handle==0||live==null)return live;
 int std=standardOrientation(handle);          /* 'L', 'P' or 0 */
 if(std==0)return live;
 char lock=(char)orientationLock(handle);
 boolean landscape=std=='L';
 if((lock==0||lock==std)&&live.getWidth()!=live.getHeight()&&
    (live.getWidth()>live.getHeight())==landscape)return live;
 int[] icon=faceIcon(handle,432);
 if(icon==null||icon.length<3)return live;
 int w=icon[icon.length-2],h=icon[icon.length-1];
 return Bitmap.createBitmap(icon,0,w,w,h,Bitmap.Config.ARGB_8888);
}
void saveShortcutIcon(String m,Bitmap face){
 int size=432,safe=size*66/108;   /* 108 dp adaptive icon, 66 dp safe circle */
 Bitmap icon=Bitmap.createBitmap(size,size,Bitmap.Config.ARGB_8888);
 Canvas c=new Canvas(icon);c.drawColor(BACKGROUND);
 float k=Math.min((float)safe/face.getWidth(),(float)safe/face.getHeight());
 float w=face.getWidth()*k,h=face.getHeight()*k;
 c.drawBitmap(face,null,new RectF((size-w)/2,(size-h)/2,(size+w)/2,(size+h)/2),new Paint(Paint.FILTER_BITMAP_FLAG));
 File f=shortcutIconFile(m);f.getParentFile().mkdirs();
 try(FileOutputStream out=new FileOutputStream(f)){icon.compress(Bitmap.CompressFormat.PNG,100,out);}catch(IOException ex){return;}
 updateShortcuts();
}
android.content.pm.ShortcutInfo shortcut(String m,int rank){
 return new android.content.pm.ShortcutInfo.Builder(this,shortcutId(m)).setShortLabel(calculatorName(m))
  .setLongLabel("Open the "+calculatorName(m)).setIcon(shortcutIcon(m)).setIntent(calculatorIntent(m)).setRank(rank).build();
}
/** The recent calculators, newest first. */
ArrayList<String> recentCalculators(){
 ArrayList<String> out=new ArrayList<>();
 for(String m:getPreferences(0).getString(RECENT,"").split(","))if(!m.isEmpty()&&models!=null&&Arrays.asList(models).contains(m)&&!out.contains(m))out.add(m);
 return out;
}
void recentCalculator(String m){
 ArrayList<String> list=recentCalculators();list.remove(m);list.add(0,m);
 getPreferences(0).edit().putString(RECENT,String.join(",",list)).apply();
 updateShortcuts();
 android.content.pm.ShortcutManager sm=getSystemService(android.content.pm.ShortcutManager.class);
 if(sm!=null)try{sm.reportShortcutUsed(shortcutId(m));}catch(RuntimeException ignored){}
}
/** Dynamic shortcuts: the most recent calculators the launcher can show. */
void updateShortcuts(){
 android.content.pm.ShortcutManager sm=getSystemService(android.content.pm.ShortcutManager.class);
 if(sm==null)return;
 ArrayList<android.content.pm.ShortcutInfo> list=new ArrayList<>();
 ArrayList<String> recent=recentCalculators();int max=Math.min(4,sm.getMaxShortcutCountPerActivity());
 for(int i=0;i<recent.size()&&i<max;i++)list.add(shortcut(recent.get(i),i));
 try{sm.setDynamicShortcuts(list);}catch(RuntimeException ex){/* rate-limited or rejected: keep the old list */}
}
/** Calculator > Add to home screen: ask the launcher to pin a shortcut. */
void pinCalculator(String m){
 android.content.pm.ShortcutManager sm=getSystemService(android.content.pm.ShortcutManager.class);
 if(sm==null||!sm.isRequestPinShortcutSupported()){message("This launcher cannot add shortcuts to the home screen.");return;}
 try{if(!sm.requestPinShortcut(shortcut(m,0),null))message("The launcher declined the shortcut.");}
 catch(RuntimeException ex){message("Cannot add the shortcut: "+ex.getMessage());}
}
/** A shortcut's calculator: switch to it (as Choose calculator… does). */
void openFromIntent(Intent intent){
 String m=intent==null?null:intent.getStringExtra(EXTRA_MODEL);
 if(m==null)return;
 if(handle==0&&models==null){model=m;return;}   /* still preparing: finishStartup opens it */
 if(m.equals(model)||models==null||!Arrays.asList(models).contains(m))return;
 if(drawer!=null)drawer.closeNow();
 beforeLeaving("opening the "+calculatorName(m),()->select(m));
}
private static final String PROGRAM_EDITS="Program Memory", REGISTER_EDITS="Internal Debugger registers";
// Visit every owner, including editors hidden by another page and dialog
// fields that can be open when a launcher shortcut arrives.
private Set<String> pendingToolEdits(){
 Set<String> names=new LinkedHashSet<>();
 if(programMemory.hasEdits())names.add(PROGRAM_EDITS);
 if(nutRam!=null&&nutRam.hasEdits())names.add("Nut RAM Editor");
 if(stackValues!=null&&stackValues.hasEdits())names.add("Stack and registers");
 if(registerEditor!=null&&registerEditor.dirty())names.add(REGISTER_EDITS);
 for(DebuggerListing listing:new DebuggerListing[]{programDebugger,paneProgramDebugger})
  if(listing!=null&&listing.hasEdits())names.add("Program Debugger stack");
 for(DebugScreen screen:new DebugScreen[]{debugScreen,debugPaneScreen})
  if(screen!=null&&screen.hasEdits())names.add("Internal Debugger");
 dialogs.collectEdits(names);
 return names;
}
private AlertDialog toolQuestion;
private void beforeLeaving(String action,Runnable proceed){
 resolveToolEdits(action,proceed,true);
}
private void beforeClearing(String action,Runnable proceed){
 // Applying to the calculator about to be erased would lose the edit too.
 resolveToolEdits(action,proceed,false);
}
private void resolveToolEdits(String action,Runnable proceed,boolean allowApply){
 if(showing(toolQuestion))return;
 Set<String> names=pendingToolEdits();
 if(names.isEmpty()){proceed.run();return;}
 if(allowApply&&names.size()==1){
  if(names.contains(REGISTER_EDITS)){registerEditor.resolve(action,proceed,true);return;}
  if(names.contains(PROGRAM_EDITS)&&programMemory.canApply()){programMemory.resolve(action,proceed);return;}
 }
 toolQuestion=dialogs.builder().setTitle("Discard edits?")
   .setMessage("Discard unapplied edits before "+action+"?\n\n"+String.join("\n",names))
   .setNegativeButton("Discard edits",(d,w)->proceed.run())
   .setNeutralButton("Cancel",null).show();
 Button cancel=toolQuestion.getButton(AlertDialog.BUTTON_NEUTRAL);
 cancel.setFocusableInTouchMode(true);
 cancel.requestFocus();
}
@Override protected void onNewIntent(Intent intent){super.onNewIntent(intent);setIntent(intent);openFromIntent(intent);}
/** The menu button, as Emu71Android's (content_main.xml
 *  button_menu): a 48 dp transparent ImageButton at the upper left, 5 dp
 *  below the top, showing the Material "more vert" three dots, tinted white
 *  or black for contrast with what lies behind it (Emu71Android's luminance
 *  rule). It opens the left drawer; there is no other menu. */
ImageButton menuButton;
/** The tint now on the menu button (Color.WHITE or Color.BLACK), for tests. */
int menuTint=Color.WHITE;
private ImageButton menuButton(){
 ImageButton b=new ImageButton(this);
 b.setImageResource(R.drawable.ic_more_vert);b.setBackgroundColor(Color.TRANSPARENT);
 b.setScaleType(ImageView.ScaleType.CENTER);b.setColorFilter(menuTint);
 b.setContentDescription("Menu");b.setFocusable(false);
 if(Build.VERSION.SDK_INT>=29)b.setForceDarkAllowed(false);   /* Its tint is chosen here, never recolored */
 b.setOnClickListener(v->{if(drawer!=null&&handle!=0)drawer.show();});
 return b;
}
/** Emu71Android's rule: white dots on a dark background, black on a light
 *  one, from the luminance of the calculator pixels behind the button. */
void tintMenuButton(double luminance){
 int tint=luminance<0.5?Color.WHITE:Color.BLACK;
 if(menuButton!=null&&tint!=menuTint){menuTint=tint;menuButton.setColorFilter(tint);}
}
/** The points sampled, as fractions of the button: the
 *  three dots and what lies right around them, not the whole 48 dp square,
 *  so a face edge crossing the square below or beside the dots does not
 *  turn them black over a dark background. */
static final float[] MENU_DOTS_X={0.38f,0.5f,0.62f},MENU_DOTS_Y={0.3f,0.5f,0.7f};
/** The same rule on every page. The calculator samples
 *  its face as it draws; any other page (back label, debugger, tools) is
 *  drawn small to find what lies behind the button there. The tint chosen
 *  over a light face no longer stays black over a page's dark header. */
void retintMenuButton(){
 if(menuButton==null||menuButton.getWidth()<=0||pager==null||pager.outgoing!=null)return;
 if(page==0){if(view!=null)view.invalidate();return;}
 View behind=page==PANE_BACK?backView:page==PANE_DEBUGGER?debugView:toolPage;
 if(behind==null||behind.getWidth()<=0)return;
 int[] at=new int[2],me=new int[2];menuButton.getLocationInWindow(at);behind.getLocationInWindow(me);
 int bw=menuButton.getWidth(),bh=menuButton.getHeight(),w=Math.max(1,bw/4),h=Math.max(1,bh/4);
 Bitmap small=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
 Canvas c=new Canvas(small);
 c.drawColor(getColor(R.color.calculator_surround));
 c.scale(w/(float)bw,h/(float)bh);c.translate(me[0]-at[0],me[1]-at[1]);
 behind.draw(c);
 double sum=0;
 for(int i=1;i<=3;i++)for(int j=1;j<=3;j++){
  int px=small.getPixel(Math.min(w-1,(int)(w*MENU_DOTS_X[i-1])),Math.min(h-1,(int)(h*MENU_DOTS_Y[j-1])));
  sum+=(0.2126*Color.red(px)+0.7152*Color.green(px)+0.0722*Color.blue(px))/255.0;
 }
 small.recycle();
 tintMenuButton(sum/9);
}
/* A touch that starts within edgeWidth() of the left edge is held
   back until it either drags right (the drawer follows it) or turns out to
   be anything else (a tap, a hold, a vertical drag), in which case the held
   events are delivered unchanged; a key at the edge then presses as usual.

   The drawer starts to follow after 24 dp (36 dp right after a key), a drag
   that is mostly to the right. Where nothing under the finger can use a long
   touch (the calculator, off its keys and switches) the finger may rest as
   long as it likes first. A key is passed on after 80 ms, as soon as it is
   released, or as soon as the finger moves away other than to the right,
   and counts that time against the calculator's own tap timeout, so it
   presses when the keys in the other columns do; a swipe that begins later is
   a key press, not the menu. Anywhere else the finger is given up after half
   a second.

   Under gesture navigation Android takes a swipe that starts in the first
   30 dp or so as Back, except in the band of the left edge the app excludes.
   A swipe that starts a little further in is the app's. */
private static final int DRAWER_OPEN_DP=64,FLICK_DP=32,FLICK_DP_PER_SECOND=300;
private int edgeState,systemEdge;private float edgeX,edgeY,edgeStart;private final ArrayList<MotionEvent> edgeHeld=new ArrayList<>();
private android.view.VelocityTracker edgeSpeed;
/* A frame callback, so a drag that has already arrived is handled first. */
private final android.view.Choreographer.FrameCallback edgeTimeout=t->edgeTimedOut();
private static final int KEY_HOLD_MS=80,EDGE_HOLD_MS=500;
private boolean edgeOnKey,edgeMovingRight;
private void edgeTimedOut(){
 if(edgeState!=1)return;
 /* A key is passed on after a short wait, as keys in the other columns are,
    unless the finger is already on its way right. */
 if(edgeOnKey&&edgeMovingRight){
  edgeOnKey=false;android.view.Choreographer.getInstance().postFrameCallbackDelayed(edgeTimeout,EDGE_HOLD_MS-KEY_HOLD_MS);return;
 }
 edgeRelease();
}
private void edgeDone(){
 edgeState=0;android.view.Choreographer.getInstance().removeFrameCallback(edgeTimeout);
 if(edgeSpeed!=null){edgeSpeed.recycle();edgeSpeed=null;}
}
private void edgeRelease(){
 edgeDone();
 ArrayList<MotionEvent> held=new ArrayList<>(edgeHeld);edgeHeld.clear();
 /* The calculator waits the tap timeout for a swipe before it presses a key;
    the time already spent here counts. */
 if(view!=null&&!held.isEmpty())view.tapCredit=Math.max(0,SystemClock.uptimeMillis()-held.get(0).getEventTime());
 for(MotionEvent e:held){super.dispatchTouchEvent(e);e.recycle();}
 if(view!=null)view.tapCredit=0;
}
/** 0: the calculator, off its keys and switches; 1: on one; 2: anywhere else. */
private int edgeTarget(MotionEvent e){
 if(page!=0||view==null||!view.isShown())return 2;
 int[] at=new int[2];view.getLocationInWindow(at);
 float x=e.getX()-at[0],y=e.getY()-at[1];
 if(x<0||y<0||x>=view.getWidth()||y>=view.getHeight())return 2;
 return view.onControl(x,y)?1:0;
}
@Override public boolean dispatchTouchEvent(MotionEvent e){
 quiet.input(System.nanoTime());
 int action=e.getActionMasked();
 if(action==MotionEvent.ACTION_DOWN){
  finishPaste(true);
  /* With the side pane open, a touch on the calculator
     side (with the pane closed, anywhere) puts the keys back in the
     calculator — the pane's editors must not hold key focus. */
  if(handle!=0&&view!=null&&!drawer.shown()&&page==0&&(!sidePaneOpen()||splitterBar==null||(sidePaneLeft()?e.getX()>splitterBar.getRight():e.getX()<splitterBar.getLeft())))view.requestFocus();
 }
 if(drawer==null||handle==0)return super.dispatchTouchEvent(e);
 float slop=ViewConfiguration.get(this).getScaledTouchSlop();
 if(edgeState==0&&action==MotionEvent.ACTION_DOWN&&!drawer.shown()&&e.getX()<edgeWidth()){
  edgeState=1;edgeX=e.getX();edgeY=e.getY();edgeHeld.add(MotionEvent.obtain(e));
  edgeSpeed=android.view.VelocityTracker.obtain();edgeSpeed.addMovement(e);
  edgeStart=(view.recentKey(e.getDownTime())?4.5f:3f)*slop;
  int target=edgeTarget(e);edgeOnKey=target==1;edgeMovingRight=false;
  if(target!=0)android.view.Choreographer.getInstance().postFrameCallbackDelayed(edgeTimeout,target==1?KEY_HOLD_MS:EDGE_HOLD_MS);
  return true;
 }
 if(edgeState==0)return super.dispatchTouchEvent(e);
 edgeSpeed.addMovement(e);
 float dx=e.getX()-edgeX,dy=e.getY()-edgeY;
 edgeMovingRight=dx>slop&&dx>1.5f*Math.abs(dy);
 if(edgeState==1){
  if((action==MotionEvent.ACTION_MOVE||action==MotionEvent.ACTION_UP)&&dx>edgeStart&&dx>1.5f*Math.abs(dy)){
   edgeState=2;android.view.Choreographer.getInstance().removeFrameCallback(edgeTimeout);
   for(MotionEvent held:edgeHeld)held.recycle();edgeHeld.clear();
  }else{
   edgeHeld.add(MotionEvent.obtain(e));
   if(action!=MotionEvent.ACTION_MOVE||Math.abs(dy)>2*slop&&1.5f*Math.abs(dy)>=dx||dx<-slop)edgeRelease();
   return true;
  }
 }
 if(action==MotionEvent.ACTION_MOVE||action==MotionEvent.ACTION_UP)drawer.drag(Math.max(0,dx-edgeStart));
 if(action==MotionEvent.ACTION_UP){
  /* Opens past a short way, or with a quick short flick; not if it is being
     pushed back. */
  float density=getResources().getDisplayMetrics().density,speed;
  edgeSpeed.computeCurrentVelocity(1000);speed=edgeSpeed.getXVelocity()/density;
  drawer.settle(speed>-FLICK_DP_PER_SECOND&&(dx>=DRAWER_OPEN_DP*density||speed>=FLICK_DP_PER_SECOND&&dx>=FLICK_DP*density));
  edgeDone();
 }else if(action==MotionEvent.ACTION_CANCEL){drawer.settle(false);edgeDone();}
 return true;
}
/** A calculator key pressed while paused is ignored by the core; say
 *  so with a toast (pause_notice.h: the shared words, shown again at most
 *  once per NP_PAUSE_NOTICE_MS). Keys are what np_point_on_key and
 *  np_host_key_mapped report, as on Win32. */
int pausedNotices;String lastPausedNotice;private long pausedNoticeAt;private Toast pausedToast;
static final String PAUSED_NOTICE=pauseNoticeText()+". Open the menu and tap Pause to resume.";
void pausedNotice(){
 if(handle==0||running(handle))return;
 long now=SystemClock.uptimeMillis();
 if(pausedToast!=null&&now-pausedNoticeAt<pauseNoticeMs())return;
 pausedNoticeAt=now;pausedNotices++;lastPausedNotice=PAUSED_NOTICE;
 if(pausedToast!=null)pausedToast.cancel();
 pausedToast=Toast.makeText(this,PAUSED_NOTICE,Toast.LENGTH_SHORT);pausedToast.show();
}
/** The menu as a drawer that slides in from the left, with the
 *  model in its header. Built from the same menu model as the popup. */
final class MenuDrawer extends FrameLayout {
 final View scrim=new View(MainActivity.this);
 final LinearLayout panel=new LinearLayout(MainActivity.this);
 final TextView title=new TextView(MainActivity.this),subtitle=new TextView(MainActivity.this);
 final LinearLayout items=new LinearLayout(MainActivity.this);
 final ScrollView scroll=new ScrollView(MainActivity.this);
 final LinearLayout header=new LinearLayout(MainActivity.this);
 float offset;int insetTop,insetBottom,insetLeft;private android.animation.ValueAnimator animator;
 private float downX,downY;private boolean dragging;
 /** Visible rows, for tests: the menu items in drawer order. */
 final ArrayList<MenuItem> rows=new ArrayList<>();
 MenuDrawer(){
  super(MainActivity.this);
  setVisibility(GONE);
  scrim.setBackgroundColor(Color.BLACK);scrim.setAlpha(0);scrim.setOnClickListener(v->close());
  scrim.setContentDescription("Close menu");
  addView(scrim,new LayoutParams(LayoutParams.MATCH_PARENT,LayoutParams.MATCH_PARENT));
  panel.setOrientation(LinearLayout.VERTICAL);panel.setBackgroundColor(getColor(R.color.tool_surface));panel.setElevation(dp(16));
  panel.setClickable(true);
  header.setOrientation(LinearLayout.VERTICAL);header.setBackgroundColor(Color.rgb(38,50,56));
  title.setTextColor(Color.WHITE);title.setTextSize(20);title.setTypeface(Typeface.DEFAULT_BOLD);
  subtitle.setTextColor(Color.rgb(200,210,214));subtitle.setTextSize(13);
  header.addView(title);header.addView(subtitle);
  panel.addView(header,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,LinearLayout.LayoutParams.WRAP_CONTENT));
  items.setOrientation(LinearLayout.VERTICAL);
  scroll.addView(items);
  panel.addView(scroll,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,0,1));
  addView(panel,new LayoutParams(panelWidth(),LayoutParams.MATCH_PARENT,Gravity.START));
  apply();
 }
 int panelWidth(){int w=getResources().getDisplayMetrics().widthPixels;return Math.min(dp(320),w-dp(56));}
 /** The panel width follows the window width after an in-place rotation. */
 void resize(){LayoutParams lp=(LayoutParams)panel.getLayoutParams();lp.width=panelWidth();panel.setLayoutParams(lp);apply();}
 void inset(int top,int bottom,int left){insetTop=top;insetBottom=bottom;insetLeft=left;
  header.setPadding(dp(20)+left,dp(20)+top,dp(16),dp(16));items.setPadding(left,dp(4),0,dp(8)+bottom);}
 /** Submenu rows the drawer has expanded in place. */
 final HashSet<Integer> expandedSubmenus=new HashSet<>();
 boolean shown(){return getVisibility()==VISIBLE;}
 boolean open(){return shown()&&offset==1;}
 void refresh(){
  title.setText(menuTitle());String sub=menuSubtitle();subtitle.setText(sub);subtitle.setVisibility(sub.isEmpty()?GONE:VISIBLE);
  items.removeAllViews();rows.clear();
  Menu m=new PopupMenu(MainActivity.this,this).getMenu();populateMenu(m,false);prepareMenu(m);hideSettings(m);
  int group=-1;
  for(int i=0;i<m.size();i++){
   MenuItem item=m.getItem(i);if(!item.isVisible())continue;
   if(item.getGroupId()!=group){
    group=item.getGroupId();
    TextView section=new TextView(MainActivity.this);section.setText(SECTIONS[group].toUpperCase(Locale.ROOT));
    section.setTextSize(12);section.setTypeface(Typeface.DEFAULT_BOLD);section.setTextColor(getColor(R.color.menu_section));
    section.setPadding(dp(20),dp(group==m.getItem(0).getGroupId()?8:16),dp(16),dp(4));
    if(items.getChildCount()>0){View rule=new View(MainActivity.this);rule.setBackgroundColor(getColor(R.color.menu_divider));
     LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,Math.max(1,dp(1)));lp.topMargin=dp(6);items.addView(rule,lp);}
    items.addView(section);
   }
   TextView row=new TextView(MainActivity.this);
   row.setTextSize(15);row.setGravity(Gravity.CENTER_VERTICAL);
   row.setMinHeight(dp(44));row.setPadding(dp(20),0,dp(16),0);
   android.util.TypedValue ripple=new android.util.TypedValue();
   getTheme().resolveAttribute(android.R.attr.selectableItemBackground,ripple,true);row.setBackgroundResource(ripple.resourceId);
   if(item.hasSubMenu()){
    /* The drawer expands submenus in place (View >
       Preferences, Edit > Reset), since the drawer has no popup stack. */
    boolean open=expandedSubmenus.contains(item.getItemId());
    row.setText(item.getTitle()+(open?"  \u25BE":"  \u25B8"));
    row.setTypeface(Typeface.DEFAULT_BOLD);
    row.setOnClickListener(v->{if(!expandedSubmenus.remove(item.getItemId()))expandedSubmenus.add(item.getItemId());refresh();});
    items.addView(row);rows.add(item);
    if(open)for(int j=0;j<item.getSubMenu().size();j++){
     MenuItem child=item.getSubMenu().getItem(j);if(!child.isVisible())continue;
     TextView subView=new TextView(MainActivity.this);
     subView.setText("   "+child.getTitle()+(child.isCheckable()&&child.isChecked()?"  \u2713":""));
     subView.setTextSize(14);subView.setGravity(Gravity.CENTER_VERTICAL);subView.setMinHeight(dp(40));
     subView.setPadding(dp(36),0,dp(16),0);
     android.util.TypedValue ripple2=new android.util.TypedValue();
     getTheme().resolveAttribute(android.R.attr.selectableItemBackground,ripple2,true);
     subView.setBackgroundResource(ripple2.resourceId);
     if(child.isEnabled()){
      subView.setTextColor(getColor(R.color.tool_text));
      subView.setOnClickListener(v->{close();onOptionsItemSelected(child);});
     }else{
      subView.setTextColor(Color.rgb(158,158,158));subView.setClickable(false);
      subView.setContentDescription(child.getTitle()+", not available");
     }
     items.addView(subView);rows.add(child);
    }
    continue;
   }
   row.setText(item.getTitle()+(item.isCheckable()&&item.isChecked()?"  \u2713":""));
   if(item.isCheckable())row.setContentDescription(item.getTitle()+(item.isChecked()?", on":", off"));
   /* A row whose item is disabled (prepareMenu: Firmware
      without a choice, Variant with none) shows grey and does nothing, as
      the popup menu greys it; it is still visible, so the user can see the
      choice exists. */
   if(item.isEnabled()){
    row.setTextColor(getColor(R.color.tool_text));
    row.setOnClickListener(v->{close();onOptionsItemSelected(item);});
   }else{
    row.setTextColor(Color.rgb(158,158,158));
    row.setClickable(false);
    row.setContentDescription(item.getTitle()+", not available");
   }
   items.addView(row);rows.add(item);
  }
  /* The scroll position survives refresh() so expanding a submenu in place
      does not jump the list back to the top; a fresh open
     resets it (show()/drag()). */
 }
 private void apply(){
  panel.setTranslationX(-(1-offset)*panelWidth());scrim.setAlpha(0.45f*offset);
 }
 private void set(float value){offset=Math.max(0,Math.min(1,value));apply();}
 void drag(float dx){
  if(!shown()){refresh();setVisibility(VISIBLE);scroll.scrollTo(0,0);}
  set(dx/panelWidth());
 }
 /** Finishes a drag from the edge. */
 void settle(boolean open){animateTo(open?1:0);}
 void show(){if(!shown()){refresh();setVisibility(VISIBLE);set(0);scroll.scrollTo(0,0);}animateTo(1);}
 void close(){if(shown())animateTo(0);}
 void closeNow(){if(animator!=null)animator.cancel();set(0);setVisibility(GONE);}
 private void animateTo(float target){
  if(animator!=null)animator.cancel();
  animator=android.animation.ValueAnimator.ofFloat(offset,target);
  animator.setDuration((long)(220*Math.abs(target-offset))+1);
  animator.addUpdateListener(a->set((Float)a.getAnimatedValue()));
  animator.addListener(new android.animation.AnimatorListenerAdapter(){
   boolean cancelled;
   @Override public void onAnimationCancel(android.animation.Animator a){cancelled=true;}
   @Override public void onAnimationEnd(android.animation.Animator a){
    if(!cancelled&&target==0){setVisibility(GONE);if(view!=null)view.requestFocus();}
    if(!cancelled&&target==1)announceForAccessibility("Menu, "+menuTitle());}
  });
  animator.start();
 }
 /* A leftward drag on the open drawer closes it, following the finger. */
 @Override public boolean onInterceptTouchEvent(MotionEvent e){
  int action=e.getActionMasked();
  if(action==MotionEvent.ACTION_DOWN){downX=e.getX();downY=e.getY();dragging=false;}
  else if(action==MotionEvent.ACTION_MOVE&&!dragging){
   float dx=e.getX()-downX,dy=e.getY()-downY;
   if(-dx>ViewConfiguration.get(MainActivity.this).getScaledTouchSlop()&&-dx>2*Math.abs(dy))dragging=true;
  }
  return dragging;
 }
 @Override public boolean onTouchEvent(MotionEvent e){
  int action=e.getActionMasked();
  if(action==MotionEvent.ACTION_DOWN){downX=e.getX();downY=e.getY();return true;}
  if(action==MotionEvent.ACTION_MOVE){dragging=true;set(1+Math.min(0,e.getX()-downX)/panelWidth());return true;}
  if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL){
   if(dragging){dragging=false;animateTo(offset>0.65f?1:0);}
   else if(action==MotionEvent.ACTION_UP&&e.getX()>panel.getRight())close();
   return true;
  }
  return true;
 }
}
private String[] scanModels(){
  TreeSet<String> ids=new TreeSet<>();
  for(String root:new String[]{"faceplates","calculators"}){
   File installed=new File(getFilesDir(),root);
   String[] children=installed.list();
   if(children==null)continue;
   for(String dir:children){
    String id=modelOfFolder(dir);
    if(id.matches("[a-z0-9][a-z0-9-]{0,31}")&&new File(installed,dir+"/"+id+".kml").isFile())ids.add(id);
   }
  }
  return ids.toArray(new String[0]);
 }

/** The calculator comes first, followed by the same available tools as the side pane. */
private SidePane.Tool pageTool(int id){
 for(SidePane.Tool tool:sidePane.tools)if(tool.id()==id&&tool.available())return tool;
 return null;
}
private View pageView(int id){
 if(id==0)return view;
 if(id==PANE_BACK)return backView;
 if(id==PANE_DEBUGGER)return debugView;
 return toolPage;
}
private void showPage(int target){
 if(pager==null||sidePane==null||handle==0)return;
 pager.finishSlide();
 SidePane.Tool tool=target==0||sidePaneOpen()?null:pageTool(target);
 if(tool==null)target=0;
 View next=pageView(target);
 if(target!=page||next!=toolPage||toolPage.getChildCount()==0){
  toolPage.removeAllViews();
  pagerPrinter=null;
  if(next==toolPage)pagerPrinter=buildToolPage(tool,toolPage);
 }
 view.setVisibility(next==view?View.VISIBLE:View.INVISIBLE);
 backView.setVisibility(next==backView?View.VISIBLE:View.GONE);
 debugView.setVisibility(next==debugView?View.VISIBLE:View.GONE);
 toolPage.setVisibility(next==toolPage?View.VISIBLE:View.GONE);
 selectPage(target,tool);
}
private PrinterPane buildToolPage(SidePane.Tool tool,FrameLayout host){
 LinearLayout column=new LinearLayout(this);
 column.setOrientation(LinearLayout.VERTICAL);
 column.setBackgroundColor(Color.rgb(24,24,24));
 TextView title=new TextView(this);
 title.setMinHeight(dp(54));
 title.setText(tool.label());title.setTextColor(Color.WHITE);title.setTextSize(16);
 title.setPadding(dp(54),dp(12),dp(12),dp(10));
 column.addView(title);
 View content=tool.content(false);
 if(content.getParent() instanceof ViewGroup)((ViewGroup)content.getParent()).removeView(content);
 column.addView(content,new LinearLayout.LayoutParams(-1,0,1));
 column.addView(showCalculatorBar());
 host.addView(column,new FrameLayout.LayoutParams(-1,-1));
 return content instanceof PrinterPane?(PrinterPane)content:null;
}
private void selectPage(int target,SidePane.Tool tool){
 page=target;
 if(page==0)view.requestFocus();
 if(page==PANE_DEBUGGER){if(debugScreen!=null)debugScreen.hostRegisters();refreshDebugger();}
 updateBarIcons();
 pager.announceForAccessibility(tool==null?"Calculator":tool.label());
 if(menuButton!=null)menuButton.post(this::retintMenuButton);
}
private int adjacentPage(int direction){
 ArrayList<Integer> pages=new ArrayList<>();
 pages.add(0);
 for(SidePane.Tool tool:sidePane.tools)if(tool.available())pages.add(tool.id());
 int target=pages.indexOf(page)+direction;
 return target>=0&&target<pages.size()?pages.get(target):-1;
}
/** The active and adjacent pages share the viewport while a horizontal drag settles. */
private final class ToolPager extends FrameLayout {
 private final ViewConfiguration configuration=ViewConfiguration.get(MainActivity.this);
 private final int slop=configuration.getScaledTouchSlop();
 private float startX,startY,offset;
 private boolean tracking,dragging,dispatching;
 private VelocityTracker velocity;
 private View outgoing,incoming;
 private int direction,adjacent=-1;
 private boolean advance;
 private PrinterPane incomingPrinter;
 private android.animation.ValueAnimator animation;
 ToolPager(){super(MainActivity.this);}
 @Override public boolean dispatchTouchEvent(MotionEvent event){
  int action=event.getActionMasked();
  if(action==MotionEvent.ACTION_DOWN){
   finishSlide();
   if(velocity!=null)velocity.recycle();
   velocity=VelocityTracker.obtain();
  }
  if(velocity!=null)velocity.addMovement(event);
  dispatching=true;
  try{return super.dispatchTouchEvent(event);}finally{
   dispatching=false;
   if((action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL)&&velocity!=null){
    velocity.recycle();velocity=null;
   }
  }
 }
 @Override public void requestDisallowInterceptTouchEvent(boolean disallow){
  // A spinner can make a deferred request after the finger has moved. Its
  // requests during touch dispatch and a scrolling child's requests still win.
  if(disallow&&tracking&&!dispatching)return;
  if(disallow)tracking=false;
  super.requestDisallowInterceptTouchEvent(disallow);
 }
 private boolean canDrag(){
  if(page==0)return view.slideId<0&&!view.pinching&&view.zoom<=1.01f
    &&(view.keyPending||view.displayGesture);
  return page!=PANE_BACK||pagerBackZoom==null||!pagerBackZoom.zoomed();
 }
 @Override public boolean onInterceptTouchEvent(MotionEvent event){
  switch(event.getActionMasked()){
   case MotionEvent.ACTION_DOWN:
    tracking=!sidePaneOpen();
    startX=event.getX();startY=event.getY();
    break;
   case MotionEvent.ACTION_MOVE:
    if(tracking&&startDrag(event))return true;
    break;
   case MotionEvent.ACTION_POINTER_DOWN:
   case MotionEvent.ACTION_UP:
   case MotionEvent.ACTION_CANCEL:tracking=false;break;
  }
  return false;
 }
 /* On the calculator, how much of the finger's travel moves
    nothing. The page follows from there, so it never jumps. */
 private float deadZone;
 private float beyond(float dx){return dx-Math.max(-deadZone,Math.min(deadZone,dx));}
 private boolean startDrag(MotionEvent event){
  float dx=event.getX()-startX,dy=event.getY()-startY;
  if(Math.abs(dy)>slop&&Math.abs(dy)>=Math.abs(dx))tracking=false;
  float start=page==0?view.swipeDistance(event.getDownTime()):slop;
  if(!tracking||Math.abs(dx)<=start||Math.abs(dx)<=(page==0?2:1)*Math.abs(dy))return false;
  if(!canDrag()){tracking=false;return false;}
  if(page==0&&view.keyPending)view.keySwipes++;
  outgoing=pageView(page);
  dragging=true;
  deadZone=page==0?start:0;
  drag(beyond(dx));
  return true;
 }
 @Override public boolean onTouchEvent(MotionEvent event){
  float dx=event.getX()-startX;
  switch(event.getActionMasked()){
   case MotionEvent.ACTION_MOVE:
    if(dragging)drag(beyond(dx));
    else if(tracking)startDrag(event);
    break;
   case MotionEvent.ACTION_UP:
    if(dragging){
     drag(beyond(dx));
     velocity.computeCurrentVelocity(1000,configuration.getScaledMaximumFlingVelocity());
     float vx=velocity.getXVelocity(),vy=velocity.getYVelocity();
     boolean fling=Math.abs(vx)>=4*configuration.getScaledMinimumFlingVelocity()&&Math.abs(vx)>Math.abs(vy);
     /* The distance to turn counts from where the finger went down, as before. */
     boolean turn=fling?vx*offset>0&&Math.abs(dx)>slop:offset*dx>0&&Math.abs(dx)>=getWidth()*.15f;
     settle(incoming!=null&&turn,fling?Math.abs(vx):0);
    }
    tracking=false;
    break;
   case MotionEvent.ACTION_POINTER_DOWN:
   case MotionEvent.ACTION_CANCEL:
    if(dragging)settle(false,0);
    tracking=false;
    break;
  }
  return true;
 }
 private void drag(float dx){
  int requested=dx<0?1:dx>0?-1:direction;
  if(requested!=direction){
   discardIncoming();
   direction=requested;
   adjacent=adjacentPage(direction);
   if(adjacent>=0){
    incoming=pageView(adjacent);
    if(incoming==toolPage){
     FrameLayout host=new FrameLayout(MainActivity.this);
     bindPageInsets(host);
     incomingPrinter=buildToolPage(pageTool(adjacent),host);
     addView(host,new FrameLayout.LayoutParams(-1,-1));
     host.requestApplyInsets();
     incoming=host;
    }
    incoming.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
    incoming.setVisibility(VISIBLE);
   }
  }
  setOffset(incoming==null?0:Math.max(-getWidth(),Math.min(getWidth(),dx)));
 }
 private void setOffset(float dx){
  offset=dx;
  outgoing.setTranslationX(dx);
  if(incoming!=null)incoming.setTranslationX(dx+direction*getWidth());
 }
 private void discardIncoming(){
  if(incoming!=null){
   hidePage(incoming);
   incoming=null;
  }
  incomingPrinter=null;
 }
 private void hidePage(View hidden){
  hidden.setTranslationX(0);
  hidden.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_AUTO);
  if(hidden==view)hidden.setVisibility(INVISIBLE);
  else if(hidden==backView||hidden==debugView)hidden.setVisibility(GONE);
  else if(hidden==toolPage){toolPage.removeAllViews();toolPage.setVisibility(GONE);}
  else removeView(hidden);
 }
 private void settle(boolean turn,float speed){
  dragging=false;
  advance=turn;
  if(turn){
   if(incoming!=view&&incoming!=backView&&incoming!=debugView){
    if(toolPage!=outgoing)removeView(toolPage);
    toolPage=(FrameLayout)incoming;
   }
   pagerPrinter=incomingPrinter;
   outgoing.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
   incoming.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_AUTO);
   selectPage(adjacent,pageTool(adjacent));
  }
  float end=turn?-direction*getWidth():0;
  if(offset==end){finishSlide();return;}
  float remaining=Math.abs(end-offset);
  long duration=speed>0?Math.round(1000*remaining/speed):Math.round(130+140*remaining/getWidth());
  animation=android.animation.ValueAnimator.ofFloat(offset,end);
  animation.setDuration(Math.max(90,Math.min(280,duration)));
  animation.setInterpolator(new android.view.animation.DecelerateInterpolator());
  animation.addUpdateListener(a->setOffset((Float)a.getAnimatedValue()));
  animation.addListener(new android.animation.AnimatorListenerAdapter(){
   @Override public void onAnimationEnd(android.animation.Animator a){
    if(animation==a){animation=null;finishSlide();}
   }
  });
  animation.start();
 }
 void finishSlide(){
  if(animation!=null){
   android.animation.ValueAnimator previous=animation;
   animation=null;previous.cancel();
  }
  if(outgoing!=null){
   if(advance){
    hidePage(outgoing);
    incoming.setTranslationX(0);
    incoming=null;
   }else{
    outgoing.setTranslationX(0);
    discardIncoming();
   }
   outgoing=null;
   if(menuButton!=null)menuButton.post(MainActivity.this::retintMenuButton);
  }
  dragging=false;tracking=false;advance=false;direction=0;offset=0;incomingPrinter=null;
 }
 @Override protected void onSizeChanged(int w,int h,int oldW,int oldH){
  super.onSizeChanged(w,h,oldW,oldH);
  finishSlide();
 }
 @Override protected void onDetachedFromWindow(){
  finishSlide();
  if(velocity!=null){velocity.recycle();velocity=null;}
  super.onDetachedFromWindow();
 }
}
/** Return to the calculator from a full-screen tool. */
private View showCalculatorBar(){
  Button button=new Button(MainActivity.this);
  button.setText("Show calculator");button.setAllCaps(false);button.setTextSize(13);
  button.setOnClickListener(v->{if(handle!=0)showPage(0);});
  LinearLayout bar=new LinearLayout(MainActivity.this);bar.setOrientation(LinearLayout.HORIZONTAL);bar.setPadding(dp(8),dp(6),dp(8),dp(6));
  bar.addView(button,new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1));
  return bar;
 }
/** The back page: the label drawn by the core (back_diagram.c), as on every
 * frontend; since 0.16 every back is drawn, none is a photo.
 * Models without one skip the page. */
private boolean hasBackContent(){return backDiagramAvailable(model);}
/** The core's drawn back label as a bitmap, or null. */
static Bitmap backDiagramBitmap(String model){
 int[] data=backDiagram(model);
 if(data==null||data.length<3)return null;
 int w=data[0],h=data[1];
 return Bitmap.createBitmap(data,2,w,w,h,Bitmap.Config.ARGB_8888);
}
private void bindPageInsets(View pageView){
 // The Activity decor already includes its action bar in the insets it
 // dispatches to content. Adding the bar again leaves a second blank row.
 pageView.setOnApplyWindowInsetsListener((v,insets)->{
  v.setPadding(insets.getSystemWindowInsetLeft(),insets.getSystemWindowInsetTop(),
    insets.getSystemWindowInsetRight(),insets.getSystemWindowInsetBottom());
  return insets;
 });
}
/** The back page (the pager's, or the side pane's copy on a wide window):
 * the label drawn by the core (back_diagram.c), as on every frontend; since
 * 0.16 every back is drawn, none is a photo. Models without
 * one skip the page. A pane copy does not flip pages with a horizontal
 * swipe, and the pane itself provides the system-bar insets. */
private View backPage(boolean pane){
 String id=backLabel(handle);
 int[] design=backDesignSize(id);
 if(design==null||design.length<2||design[0]<=0||design[1]<=0)return new View(this);
 BackZoomView zoom=new BackZoomView(id,design);
 if(!pane)pagerBackZoom=zoom;
 zoom.setContentDescription("Back label of the "+calculatorName(model)+", drawn from the original label; sources on its footer");
 FrameLayout host=new FrameLayout(this);
 if(!pane)bindPageInsets(host);
 host.addView(zoom,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
 return host;
}
private View debugPage(){
 debugScreen=new DebugScreen(false);
 return debugScreen.build();
}
/** The debugger screen (the page, the side-pane tool): four nested tabs in this order — Registers (the
 *  pretty, editable register editor plus the raw report toggle), Debugging
 *  (pause, step, breakpoint, refresh, step multiple instructions and
 *  instruction trace), Disassembly (with the mnemonic dialect) and RAM.
 *  One instance per surface (the pager's page and the side pane's tool);
 *  the dialect choice is the activity's shared state, as the core has one
 *  dialect. Tab contents are built once and kept, so register drafts, the
 *  step count, the trace options and the dialect survive tab switches. A
 *  pane copy does not flip pages with a horizontal swipe, and the pane
 *  provides the system-bar insets. */
private final class DebugScreen {
 static final int TAB_REGISTERS=0,TAB_DEBUGGING=1,TAB_DISASSEMBLY=2,TAB_RAM=3,TAB_EXECUTION=4;
 DebuggerListing execution;
 boolean hasEdits(){return execution!=null&&execution.hasEdits();}
 final String[] TAB_NAMES={"Internal registers","Debugging","Disassembly","RAM","Execution"};
 private final boolean pane;
 int tab=TAB_REGISTERS;
 final Button pauseButton=new Button(MainActivity.this),step=new Button(MainActivity.this),marks=new Button(MainActivity.this),refresh=new Button(MainActivity.this);
 final android.widget.Spinner dialectSpinner=new android.widget.Spinner(MainActivity.this);
 final TextView programText=new TextView(MainActivity.this),rawText=new TextView(MainActivity.this),ramText=new TextView(MainActivity.this);
 final Button rawReport=new Button(MainActivity.this);
 final EditText stepCount=new EditText(MainActivity.this);
 final EditText traceBank=new EditText(MainActivity.this),traceFirst=new EditText(MainActivity.this),traceLast=new EditText(MainActivity.this);
 final CheckBox[] traceBoxes=new CheckBox[TRACE_OPTIONS.length];
 final LinearLayout tabRow=new LinearLayout(MainActivity.this);
 final FrameLayout body=new FrameLayout(MainActivity.this);
 View root,registersView,debuggingView,disassemblyView,ramView;
 /** The ink of text drawn on the debugger's dark
  *  chrome (the window theme is Material Light in the system's day and night
  *  modes alike, so the theme's default text colour is black on it). */
 static final int INK=0xffdee4e8;
 /** The register editor's place on this surface (hostRegisters). */
 LinearLayout editorSlot;
 final boolean[] usable;
 String lastDisassembly="",lastRam="",lastRaw="";
 DebugScreen(boolean inPane){
  pane=inPane;
  pauseTextColors=pauseButton.getTextColors();pauseBackground=pauseButton.getBackground();
  if(pauseBackground!=null&&pauseBackground.getConstantState()!=null){
   pausedBackground=pauseBackground.getConstantState().newDrawable().mutate();
   pausedBackground.setTint(0xffb3261e);
  }
  stylePause();
  pauseButton.setOnClickListener(b->{if(handle==0)return;paused=running(handle);pause(handle,paused);refreshDebugger();});
  step.setText("Step");
  step.setOnClickListener(b->{if(handle==0)return;
   if(!paused){paused=true;pause(handle,true);}
   stepInstruction(handle);refreshDebugger();});
  marks.setText("Breakpoint");
  marks.setOnClickListener(b->{if(handle==0)return;breakpointDialog();});
  refresh.setText("Refresh");
  refresh.setOnClickListener(b->{if(handle==0)return;refreshDebugger();});
  for(TextView output:new TextView[]{programText,rawText,ramText}){
   output.setTypeface(Typeface.MONOSPACE);
   output.setTextSize(11);
   output.setTextColor(Color.rgb(222,228,232));
   output.setPadding(dp(10),dp(8),dp(10),dp(8));
   output.setBackgroundColor(Color.rgb(34,40,44));
   output.setTextIsSelectable(true);
  }
  rawReport.setText("Show raw register report");
  rawReport.setAllCaps(false);
  rawText.setVisibility(View.GONE);
  rawReport.setOnClickListener(v->{
   boolean expand=rawText.getVisibility()!=View.VISIBLE;
   rawText.setVisibility(expand?View.VISIBLE:View.GONE);
   rawReport.setText(expand?"Hide raw register report":"Show raw register report");
   if(expand){String report=inspect(handle,false);if(!report.contentEquals(rawText.getText()))rawText.setText(report);}
  });
  stepCount.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);stepCount.setText("100");
  /* The window theme is Material Light in the system's day and night modes alike, so a control left to the theme's default text colour was black on the debugger's dark chrome. Text drawn on the chrome is set from here. */
  stepCount.setTextColor(INK);
  for(int i=0;i<traceBoxes.length;i++){traceBoxes[i]=new CheckBox(MainActivity.this);traceBoxes[i].setText(TRACE_OPTIONS[i]);traceBoxes[i].setTextSize(13);traceBoxes[i].setTextColor(INK);traceBoxes[i].setChecked(i==6);}
  String[] names=dialectNames(handle);boolean[] supported=dialectSupported(handle);
  usable=new boolean[names.length];
  String[] shown=new String[names.length];
  for(int i=0;i<names.length;i++){usable[i]=supported!=null&&i<supported.length&&supported[i];shown[i]=names[i]+(usable[i]?"":" (unsupported)");}
  ArrayAdapter<String> choices=new ArrayAdapter<String>(MainActivity.this,android.R.layout.simple_spinner_item,shown){
   @Override public View getView(int position,View convertView,android.view.ViewGroup parent){
    TextView label=(TextView)super.getView(position,convertView,parent);label.setTextColor(Color.WHITE);return label;
   }
  };
  choices.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
  dialectSpinner.setAdapter(choices);
  dialectSpinner.setContentDescription("Disassembly dialect");
  dialectSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
   @Override public void onItemSelected(AdapterView<?> parent,View item,int position,long id){
    if(position==dialectIndex)return;
    if(usable[position]){dialectIndex=position;setDialect(handle,position);refreshDebugger();}
    else{message("This dialect is unavailable for the current model.");dialectSpinner.setSelection(dialectIndex);}
   }
   @Override public void onNothingSelected(AdapterView<?> parent){}
  });
  // A model change can invalidate the previous dialect choice (e.g. Jacobs on Classic).
  if(!usable[dialectIndex]){
   for(int i=0;i<usable.length;i++)if(usable[i]){dialectIndex=i;setDialect(handle,i);break;}
  }
  dialectSpinner.setSelection(dialectIndex);
 }
 /** The tab strip: the four nested tabs in the requested order. */
 LinearLayout buildTabs(){
  tabRow.setOrientation(LinearLayout.HORIZONTAL);
  tabRow.setPadding(pane?0:dp(48),0,0,0);   // On the page the overlaid menu button covers the top-left corner, where "Registers" began
  for(int index=0;index<TAB_NAMES.length;index++){
   final int i=index;
   TextView tabView=new TextView(MainActivity.this);
   tabView.setText(TAB_NAMES[i]);tabView.setAllCaps(false);tabView.setTextSize(12);
   tabView.setPadding(dp(14),dp(10),dp(14),dp(10));
   tabView.setGravity(Gravity.CENTER_VERTICAL);
   tabView.setClickable(true);
   tabView.setContentDescription("Debugger tab: "+TAB_NAMES[i]);
   tabView.setOnClickListener(v->select(i));
   tabRow.addView(tabView,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,LinearLayout.LayoutParams.MATCH_PARENT));
  }
  styleTabs();
  return tabRow;
 }
 void styleTabs(){
  for(int i=0;i<tabRow.getChildCount();i++){
   TextView t=(TextView)tabRow.getChildAt(i);
   t.setTypeface(tab==i?Typeface.DEFAULT_BOLD:Typeface.DEFAULT);
   t.setTextColor(tab==i?Color.WHITE:Color.rgb(176,190,197));
   t.setBackgroundColor(tab==i?Color.rgb(55,71,79):Color.TRANSPARENT);
  }
 }
 /** Show that tab's cached content, building it on first use
  * (state survives tab switches). */
 void select(int wanted){
  if(tab==wanted&&body.getChildCount()>0){styleTabs();if(tab==TAB_REGISTERS)hostRegisters();refresh();return;}
  /* Opening the debugger (its Execution tab) leaves the
     calculator running, as on the web; the views refresh every 250 ms (the
     frame callback), and Pause, Break or the Debug menu stop it. */
  tab=wanted;styleTabs();body.removeAllViews();
  View content=null;
  switch(tab){
   case TAB_EXECUTION:
    if(execution==null)execution=new DebuggerListing(MainActivity.this,false);
    content=execution;break;
   case TAB_REGISTERS:
    if(registersView==null){
     LinearLayout column=new LinearLayout(MainActivity.this);column.setOrientation(LinearLayout.VERTICAL);
     column.addView(editorSlot=new LinearLayout(MainActivity.this),new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,0,1));
     LinearLayout rawBar=new LinearLayout(MainActivity.this);rawBar.setOrientation(LinearLayout.VERTICAL);rawBar.setPadding(dp(8),dp(4),dp(8),dp(8));
     rawBar.addView(rawReport);rawBar.addView(rawText);
     column.addView(rawBar,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,LinearLayout.LayoutParams.WRAP_CONTENT));
     registersView=column;
    }
    hostRegisters();
    content=registersView;break;
   case TAB_DEBUGGING:
    if(debuggingView==null){
     ScrollView scroll=new ScrollView(MainActivity.this);
     LinearLayout column=new LinearLayout(MainActivity.this);column.setOrientation(LinearLayout.VERTICAL);column.setPadding(dp(8),dp(4),dp(8),dp(12));
     LinearLayout row=new LinearLayout(MainActivity.this);row.setOrientation(LinearLayout.HORIZONTAL);
     LinearLayout.LayoutParams cell=new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1);
     for(Button button:new Button[]{pauseButton,step,marks,refresh}){button.setTextSize(12);button.setAllCaps(false);}
     row.addView(pauseButton,cell);row.addView(step,cell);row.addView(marks,cell);row.addView(refresh,cell);
     row.setPadding(pane?0:dp(48),0,0,0); // the page keeps the corner free for the overlaid menu button, which reaches into this row's top-left
     column.addView(row);
     column.addView(debugHeading("Step multiple instructions"));
     LinearLayout multi=new LinearLayout(MainActivity.this);multi.setOrientation(LinearLayout.HORIZONTAL);multi.setGravity(Gravity.CENTER_VERTICAL);
     stepCount.setTextSize(14);multi.addView(stepCount,new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1));
     Button run=new Button(MainActivity.this);run.setText("Step");run.setAllCaps(false);run.setTextSize(12);
     run.setContentDescription("Run step multiple instructions");
     run.setOnClickListener(b->{
      if(handle==0)return;
      try{int n=Integer.parseInt(stepCount.getText().toString());if(n<1||n>100000)throw new NumberFormatException();
       int done=stepInstructions(handle,n);paused=true;message("Stepped "+done+" instruction(s); paused.");refreshDebugger();
      }catch(NumberFormatException ex){message("Enter 1 through 100000 instructions.");}
     });
     multi.addView(run);
     column.addView(multi);
     column.addView(debugHeading("Instruction trace"));
     for(CheckBox box:traceBoxes)column.addView(box);
     for(EditText field:new EditText[]{traceBank,traceFirst,traceLast}){field.setSingleLine();column.addView(field);}
     traceBank.setHint("Bank (blank for all)");traceFirst.setHint("From address (hex, default 0000)");
     traceLast.setHint("Through address (hex, default FFFF)");
     LinearLayout traceRow=new LinearLayout(MainActivity.this);traceRow.setOrientation(LinearLayout.HORIZONTAL);
     Button start=new Button(MainActivity.this),stop=new Button(MainActivity.this);
     start.setText("Start trace");stop.setText("Stop / export");
     for(Button button:new Button[]{start,stop}){button.setAllCaps(false);button.setTextSize(12);}
     start.setOnClickListener(b->{if(handle==0)return;
      boolean[] options=new boolean[traceBoxes.length];for(int i=0;i<options.length;i++)options[i]=traceBoxes[i].isChecked();
      String bank=traceBank.getText().toString(),first=traceFirst.getText().toString(),last=traceLast.getText().toString();
      if(!bank.matches("[1-4]?")||!first.matches("[0-9a-fA-F]{0,4}")||!last.matches("[0-9a-fA-F]{0,4}")){
       message("Enter a bank from 1 to 4 and hexadecimal addresses.");return;
      }
      traceStart(options,bank.isEmpty()?-1:Integer.parseInt(bank)-1,first.isEmpty()?0:Integer.parseInt(first,16),
                 last.isEmpty()?65535:Integer.parseInt(last,16));});
     stop.setOnClickListener(b->{if(handle==0)return;traceStopExport();});
     traceRow.addView(start);traceRow.addView(stop);
     column.addView(traceRow);
     scroll.addView(column);
     debuggingView=scroll;
    }
    content=debuggingView;break;
   case TAB_DISASSEMBLY:
    if(disassemblyView==null){
     LinearLayout column=new LinearLayout(MainActivity.this);column.setOrientation(LinearLayout.VERTICAL);
     LinearLayout dialectRow=new LinearLayout(MainActivity.this);dialectRow.setOrientation(LinearLayout.HORIZONTAL);dialectRow.setGravity(android.view.Gravity.CENTER_VERTICAL);
     TextView dialectLabel=new TextView(MainActivity.this);dialectLabel.setText("Mnemonics");dialectLabel.setPadding(16,0,16,0);dialectLabel.setTextColor(Color.WHITE);
     dialectRow.addView(dialectLabel);dialectRow.addView(dialectSpinner,new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1));
     column.addView(dialectRow);
     ScrollView scroll=new ScrollView(MainActivity.this);scroll.addView(programText);
     column.addView(scroll,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,0,1));
     disassemblyView=column;
    }
    content=disassemblyView;break;
   case TAB_RAM:
    if(ramView==null){
     ScrollView scroll=new ScrollView(MainActivity.this);scroll.addView(ramText);
     ramView=scroll;
    }
    content=ramView;break;
  }
  if(content!=null)body.addView(content,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
  refresh();
 }
 /** The register editor is one content view,
  *  shown by whichever surface has it now (this page, or the side pane's
  *  Debugger tool). Opening the pane's debugger moved it there for good, so
  *  after the pane was disabled this page's Registers tab was empty until
  *  the calculator changed. The surface that shows the tab takes the editor
  *  back: selecting the tab again counts, and so does showing the page
  *  (MainActivity.showPage). */
 void hostRegisters(){
  if(tab!=TAB_REGISTERS||editorSlot==null)return;
  View editor=registerEditor.paneContent();
  if(editor==null||editor.getParent()==editorSlot)return;
  if(editor.getParent() instanceof ViewGroup)((ViewGroup)editor.getParent()).removeView(editor);
  editorSlot.removeAllViews();
  editorSlot.addView(editor,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,LinearLayout.LayoutParams.MATCH_PARENT));
 }
 View build(){
  LinearLayout column=new LinearLayout(MainActivity.this);column.setOrientation(LinearLayout.VERTICAL);column.setBackgroundColor(Color.rgb(24,24,24));
  if(!pane)bindPageInsets(column);   // keep controls below the status bar and action bar on edge-to-edge API 35
  android.widget.HorizontalScrollView tabs=new android.widget.HorizontalScrollView(MainActivity.this);
  tabs.addView(buildTabs());
  column.addView(tabs,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,LinearLayout.LayoutParams.WRAP_CONTENT));
  column.addView(body,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,0,1));
  if(!pane)column.addView(showCalculatorBar(),new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,LinearLayout.LayoutParams.WRAP_CONTENT));
  select(tab);
  root=column;
  return column;
 }
 android.content.res.ColorStateList pauseTextColors;
 android.graphics.drawable.Drawable pauseBackground,pausedBackground;
 /** While paused the button reads Resume and is red,
  *  as the web's Pause button is. */
 void stylePause(){
  String label=paused?"Resume":"Pause";
  if(label.contentEquals(pauseButton.getText()))return;
  pauseButton.setText(label);
  /* The background is swapped, not tinted: a background tint, even
     null, would replace the theme's own grey. */
  if(pausedBackground!=null)pauseButton.setBackground(paused?pausedBackground:pauseBackground);
  if(paused)pauseButton.setTextColor(0xffffffff);else pauseButton.setTextColor(pauseTextColors);
 }
 /** This surface's visible tab only; refreshDebugger() syncs the paused
  *  state and the other surface. */
 void refresh(){
  if(handle==0)return;
  stylePause();
  switch(tab){
   case TAB_EXECUTION: execution.refresh(handle);break;
   case TAB_REGISTERS:
    if(rawText.getVisibility()==View.VISIBLE){
     String report=inspect(handle,false);
     if(!report.contentEquals(lastRaw)){lastRaw=report;rawText.setText(report);}
    }
    break;
   case TAB_DISASSEMBLY:{
    String instructions=disassembly(handle);
    if(!instructions.contentEquals(lastDisassembly)){
     lastDisassembly=instructions;
     android.text.SpannableString styled=new android.text.SpannableString(instructions);
     int pc=instructions.indexOf("=> ");
     if(pc>=0){
      int newline=instructions.indexOf('\n',pc);
      styled.setSpan(new android.text.style.BackgroundColorSpan(Color.rgb(55,71,79)),pc,
                     newline<0?instructions.length():newline,android.text.Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
     }
     programText.setText(styled);
    }
    break;}
   case TAB_RAM:{
    String ram=inspect(handle,true);
    if(!ram.contentEquals(lastRam)){lastRam=ram;ramText.setText(ram);}
    break;}
  }
 }
 TextView debugHeading(String label){
  TextView heading=new TextView(MainActivity.this);
  heading.setText(label);
  heading.setTextColor(Color.WHITE);
  heading.setTypeface(Typeface.DEFAULT_BOLD);
  heading.setPadding(0,dp(8),0,dp(4));
  if(Build.VERSION.SDK_INT>=28)heading.setAccessibilityHeading(true);
  return heading;
 }
}
private void breakpointDialog(){
 LinearLayout fields=new LinearLayout(this);fields.setOrientation(LinearLayout.VERTICAL);fields.setPadding(24,8,24,8);
 EditText address=new EditText(this);address.setHint("Hex, 50400o, 2#5100 or HP-41 name");address.setSingleLine();address.setTag(CalculatorDialogs.DESTINATION);fields.addView(address);
 CheckBox master=new CheckBox(this);master.setText("Enable breakpoints");master.setChecked(breakpointsEnabled(handle,-1));fields.addView(master);
 master.setOnCheckedChangeListener((b,on)->breakpointsEnabled(handle,on?1:0));
 dialogs.builder().setTitle("Breakpoints (blank = current PC)").setView(fields)
 .setPositiveButton("Set",(d,w)->{if(!breakpointText(handle,address.getText().toString()))message("Invalid address/name, or breakpoint list is full.");})
 .setNeutralButton("Manage existing",(d,w)->manageBreakpoints()).setNegativeButton("Close",null).show();
}
private void manageBreakpoints(){
 String[] entries=breakpointList(handle);if(entries==null||entries.length==0){message("No breakpoints set.");return;}
 dialogs.builder().setTitle("Breakpoints").setItems(entries,(d,index)->{
  dialogs.builder().setTitle(entries[index])
   .setPositiveButton("Enable / disable",(dialog,which)->{breakpointAction(handle,index,false);manageBreakpoints();})
   .setNeutralButton("Remove",(dialog,which)->{breakpointAction(handle,index,true);manageBreakpoints();})
   .setNegativeButton("Cancel",null).show();
 }).setNegativeButton("Close",null).show();
}
private File traceFile(){return new File(getCacheDir(),"instruction-trace.txt");}
/** The trace controls live in the debugger's Debugging tab
 *  now; these run the same start/stop the former dialog's buttons did. */
static final String[] TRACE_OPTIONS={"CPU registers","Clock registers","IR registers","Octal addresses","HP-IL frames","Append to previous trace","Opcode (numeric, V41)","Module labels"};
void traceStart(boolean[] options,int bank,int first,int last){
 int flags=0;for(int i=0;i<5;i++)if(options[i])flags|=1<<i;if(options[6])flags|=32;if(options.length>7&&options[7])flags|=64;
 if(!traceFiltered(handle,traceFile().getPath(),options[5],flags,bank,first,last))message("Cannot start trace. Stop an active trace first.");
 else message("Trace started. Use Stop / export when finished.");
}
void traceStopExport(){
 String status=traceStop(handle);if(!traceFile().isFile()){message(status);return;}
 dialogs.builder().setTitle("Trace finished").setMessage(status).setPositiveButton("Export",(confirm,button)->startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"instruction-trace.txt"),109)).setNegativeButton("Close",null).show();
}
void inspectTool(int tool){
 if(tool==0){
  DebugScreen screen=sidePaneShowing(PANE_DEBUGGER)?debugPaneScreen:debugScreen;
  if(screen!=null)screen.select(DebugScreen.TAB_RAM);
 }else if(tool==1){if(!paneRoute(PANE_STACK))showPage(PANE_STACK);}
 else if(tool==2){if(!paneRoute(PANE_PROGRAMS))showPage(PANE_PROGRAMS);}
 else if(tool==3){registerEditor.resolve("opening HP-41 memory tools",this::memoryTools);}
 else{
  TextView report=new TextView(this);report.setTypeface(Typeface.MONOSPACE);report.setTextIsSelectable(true);
  report.setText(moduleInfo(handle,false));ScrollView scroll=new ScrollView(this);scroll.addView(report);
  dialogs.builder().setTitle("ROM pages").setView(scroll).setPositiveButton("Close",null).show();
 }
}
private void refreshDebugger(){
 if(handle==0)return;
 paused=!running(handle);
 if(debugScreen!=null && page==PANE_DEBUGGER)debugScreen.refresh();
 if(programDebugger!=null && page==PANE_PROGRAM_DEBUGGER)programDebugger.refresh(handle);
 if(paneProgramDebugger!=null && sidePaneShowing(PANE_PROGRAM_DEBUGGER))paneProgramDebugger.refresh(handle);
 if(debugPaneScreen!=null&&sidePaneShowing(PANE_DEBUGGER))debugPaneScreen.refresh();
}
/** Whether the side pane is showing that tool now (false with no pane). */
boolean sidePaneShowing(int tool){return sidePane!=null&&sidePane.showing(tool);}
 @Override public void onWindowFocusChanged(boolean focused){super.onWindowFocusChanged(focused);if(!focused)finishPaste(false);applySystemBars();if(focused&&view!=null)view.requestFocus();}
/* One menu model serves the edge-swipe drawer, the
   hardware menu key (sections as submenus, like the Win32 menu bar)
   and a hardware menu key. Ids are stable: tests and the register-editor
   guard refer to them.
   Labels follow Android's convention, not Win32's menu text:
   sentence case, and no shortcut hints on the clipboard items. The
   Ctrl chords themselves are unchanged; dispatchKeyEvent handles them. */
static final int G_CALC=1,G_EDIT=2,G_VIEW=3,G_CARDS=4,G_DEBUG=5,G_HP41=6,G_IO=7,G_HELP=8,
 /** View > Preferences and Edit > Reset are submenus of the
  *  View and Edit sections, not sections of their own. */
 G_PREF=9,G_RESET=10;
static final String[] SECTIONS={"","Calculator","Edit","View","Cards and printer","Debug","HP-41","Peripherals","Help"};
/** View > Preferences > Compact mode. */
static final int MENU_COMPACT=92;
/** View > Large Screen and View > Key hints: the HP-75C Large Screen (doc/native/hp75.md). */
static final int MENU_HP75_GRID=95,MENU_HP75_HINTS=96,MENU_HP75_FONT=100;
/** Calculator > HP-75 modules: the front ports, the memory slot and the Expansion Pod (doc/native/hp75.md). */
static final int MENU_HP75_MODULES=97,MENU_HP75_HPIL=102,MENU_HP75_LOAD=105;
/** Help > Show keyboard mappings: each key shows the hardware keyboard's key that
 *  presses it (a Default face). */
static final int MENU_KEYMAP_LABELS=99;
/** Help > HP documentation, HP's manuals for the open calculator, its card and its modules. */
static final int MENU_DOCS=103;
/** View > Virtual keyboard: the device's on-screen keyboard types on the HP-75C, as Emu71/Android's
 *  Virtual Keyboard does (the Large Screen, collapsed face has no keys of its own). */
static final int MENU_VIRTUAL_KEYBOARD=104;
private static final int MENU_ALLOW_BEEP=106;
/** View > Settings: every setting on one screen. The settings keep their menu items, which carry
 *  their state and behavior; the menus themselves no longer list them. */
static final int MENU_SETTINGS=107;
static final int MENU_SAVE_STATE_AS=108,MENU_OPEN_STATE=109;
SettingsScreen settingsScreen;
private void hideSettings(Menu m){
 for(int[] ids:new int[][]{CALCULATOR_SETTINGS,APP_SETTINGS,{MENU_PREFERENCES}})
  for(int id:ids){MenuItem item=m.findItem(id);if(item!=null)item.setVisible(false);}
}
private Menu settingsMenu(){
 Menu m=new PopupMenu(this,view).getMenu();populateMenu(m,false);prepareMenu(m);return m;
}
private List<MenuItem> settingsItems(Menu m,int[] ids){
 List<MenuItem> items=new ArrayList<>();
 for(int id:ids){MenuItem item=m.findItem(id);if(item!=null)items.add(item);}
 return items;
}
private String settingValue(int id){
 if(handle==0)return null;
 switch(id){
  case 30:{float speed=savedSpeed(model);for(int i=0;i<SPEED_RATIOS.length;i++)if(SPEED_RATIOS[i]==speed)return SPEED_LABELS[i];return SPEED_LABELS[2];}
  case 62:{
   List<String> pac=faceplatePacs.variants(model,skin);
   if(!pac.isEmpty()){
    String label=kmlLabel(resolveKml(model,skin));
    return label!=null?label:skin.equals(faceplatePacs.base(model,skin))?"Default":variantName(model,skin);
   }
   if(!defaultSkinSelected()||variantLabels(model).length==0)return null;
   String stored=getPreferences(0).getString(VARIANT_PREF+model,"");
   for(String label:variantLabels(model))if(label.equals(stored))return variantName(model,label);
   return hasAdaptive(model)?variantName(model,"adaptive"):"Standard";
  }
  case 63:{if(!overlayAvailable(handle))return null;int choice=overlayChoice(handle);return choice==-2?"From a file":choice<0?"Default":overlayName(choice);}
  case MENU_HP75_GRID:{int grid=hp75ScreenGrid(handle,-1);return grid<1||grid>HP75_GRIDS.length?null:HP75_GRIDS[grid-1];}
  case MENU_HP75_FONT:{String[] fonts=hp75ScreenFontNames();int font=hp75ScreenFont(handle,-1);return hp75ScreenGrid(handle,-1)<0||font<0||font>=fonts.length?null:fonts[font];}
  case MENU_HP41_FONT:{String[] fonts=hp41FontNames();int font=hp41Font(handle,-1);return font<0||font>=fonts.length?null:fonts[font];}
  default:return null;
 }
}
void showSettings(){
 if(handle==0||settingsScreen!=null&&settingsScreen.isShowing())return;
 settingsScreen=new SettingsScreen(this,new SettingsScreen.Host(){
  @Override public List<SettingsScreen.Group> groups(){
   if(handle==0)return new ArrayList<>();
   Menu m=settingsMenu();
   return Arrays.asList(new SettingsScreen.Group("This calculator: "+calculatorName(model),settingsItems(m,CALCULATOR_SETTINGS)),
     new SettingsScreen.Group("All calculators",settingsItems(m,APP_SETTINGS)));
  }
  @Override public String value(int id){return settingValue(id);}
  @Override public void choose(int id){MenuItem item=settingsMenu().findItem(id);if(item!=null)onOptionsItemSelected(item);}
 });
 settingsScreen.show();
}
private void closeSettings(){if(settingsScreen!=null){settingsScreen.dismiss();settingsScreen=null;}}
private static final float[] SPEED_RATIOS={0.25f,0.5f,1f,2f,4f,8f,0f};
private static final String[] SPEED_LABELS={"0.25x","0.5x","1x (normal)","2x","4x","8x","Maximum"};
private static final String[] HP75_GRIDS={"40 x 25","80 x 25 (default)","80 x 43","80 x 50","80 x 60"};
private static final String ALLOW_BEEP="allow-beep";
private void applyBeepPreference(){
 allowBeep(!beepSupported(handle)||getPreferences(0).getBoolean(ALLOW_BEEP,true));
}
static final int MENU_PREFERENCES=72,MENU_RESET=73,MENU_DISABLE_PINCH_ZOOM=74,MENU_SAVE_PAPER=75,MENU_COPY_PAPER_TEXT=87,MENU_SAVE_PAPER_TEXT=88,MENU_BLUE_PRINT=76,MENU_LABEL_CARD=83,MENU_RECORD_CARD=84,MENU_STACK=85,MENU_NUT_RAM=86;
private static final int[] CALCULATOR_SETTINGS={30,63,MENU_COMPACT,MENU_MAGNIFY_DISPLAY,60,58,MENU_HP75_GRID,MENU_HP75_FONT,MENU_HP75_HINTS,
  44,59,MENU_HP41_FONT};
private static final int[] APP_SETTINGS={55,MENU_ALLOW_BEEP,MENU_HOST_CLOCK,MENU_LP_NO_SLEEP,MENU_LP_GUISE,MENU_BLUE_PRINT,MENU_DISABLE_PINCH_ZOOM,61,MENU_SIDE_PANE,MENU_SIDE_PANE_LEFT,65};
private static final int REQUEST_SAVE_STATE=140,REQUEST_OPEN_STATE=141;
private static final String STATE_EXPORT="export-state.nst";
private static final int REQUEST_SAVE_PAPER=118,REQUEST_SAVE_PAPER_TEXT=119;
private static final String PAPER_EXPORT="printer-paper.png",PAPER_TEXT_EXPORT="printer-paper.txt";
private static final Object[][] MENU={
 {G_CALC,1,"Choose calculator…"},{G_CALC,54,"Add to home screen"},{G_CALC,40,"Select skin"},{G_CALC,62,"Variant"},{G_CALC,56,"Firmware"},{G_CALC,MENU_HP75_MODULES,"HP-75 modules"},{G_CALC,MENU_HP75_HPIL,"HP-75 HP-IL devices"},{G_CALC,MENU_LP_NO_SLEEP,"Disable sleep mode"},{G_CALC,MENU_LP_GUISE,"Show Panamatik calculator's keys"},{G_CALC,41,"Install calculator or skin…"},
 {G_CALC,51,"Program library"},{G_CALC,MENU_HP75_LOAD,"Load HP-75 program…"},{G_CALC,2,"Save state"},{G_CALC,3,"Restore state"},{G_CALC,MENU_SAVE_STATE_AS,"Save state as…"},{G_CALC,MENU_OPEN_STATE,"Open state…"},
 /* Pause moved to Debug; Edit gains the Reset submenu. */
 {G_EDIT,52,"Copy display as value"},{G_EDIT,45,"Copy display text"},{G_EDIT,53,"Copy display as image"},{G_EDIT,MENU_PASTE_X,"Paste as entry into X"},
 {G_EDIT,MENU_RESET,"Reset..."},{G_RESET,5,"Soft reset..."},{G_RESET,MENU_FACTORY_RESET,"Factory reset..."},
 /* The view options live under View > Preferences, in the
    requested order; Show debugger moved to Debug. */
 {G_VIEW,27,"Show calculator"},{G_VIEW,25,"Back label"},{G_VIEW,63,"Overlay"},{G_VIEW,MENU_HP75_GRID,"Large Screen grid"},{G_VIEW,MENU_HP75_FONT,"Large Screen font"},{G_VIEW,MENU_HP75_HINTS,"Show key hints"},{G_VIEW,MENU_HP41_FONT,"HP-41 display font"},{G_VIEW,MENU_VIRTUAL_KEYBOARD,"Virtual keyboard"},{G_VIEW,MENU_ROTATE_ORIENTATION,"Rotate orientation"},{G_VIEW,30,"Emulation speed"},{G_VIEW,MENU_PREFERENCES,"Preferences"},{G_VIEW,MENU_SETTINGS,"Settings\u2026"},
 {G_PREF,58,"Lock orientation"},{G_PREF,60,"Keep default proportions"},{G_PREF,MENU_MAGNIFY_DISPLAY,"Magnify display"},{G_PREF,MENU_COMPACT,"Compact mode"},{G_PREF,MENU_DISABLE_PINCH_ZOOM,"Disable pinch to zoom"},{G_PREF,61,"Full screen"},
 {G_PREF,55,"Haptic feedback on keys"},{G_PREF,MENU_ALLOW_BEEP,"Allow Beep"},{G_PREF,MENU_HOST_CLOCK,"Clock from the device"},{G_PREF,65,"Hide overflow menu link"},{G_PREF,MENU_SIDE_PANE,"Side pane"},{G_PREF,MENU_SIDE_PANE_LEFT,"Side pane on the left"},
  {G_CARDS,42,"Card library"},{G_CARDS,6,"Insert card"},{G_CARDS,7,"Insert blank card"},{G_CARDS,MENU_RECORD_CARD,"Write to card"},{G_CARDS,MENU_LABEL_CARD,"Label card…"},{G_CARDS,8,"Save returned card"},
  {G_CARDS,59,"Printer paper font"},{G_CARDS,MENU_BLUE_PRINT,"Blue print color"},{G_CARDS,9,"Printer paper"},{G_CARDS,MENU_SAVE_PAPER,"Save printer paper…"},{G_CARDS,MENU_COPY_PAPER_TEXT,"Copy printer paper as text"},{G_CARDS,MENU_SAVE_PAPER_TEXT,"Save printer paper as text…"},{G_CARDS,10,"Clear printer paper"},
 /* The debugger screen hosts Registers, Debugging (pause,
    step, breakpoint, refresh, step multiple, instruction trace),
    Disassembly and RAM, so the duplicate menu entries are gone. */
  {G_DEBUG,4,"Pause"},{G_DEBUG,26,"Internal debugger"},{G_DEBUG,90,"Program debugger"},{G_DEBUG,MENU_PROGRAM_MEMORY,"Program memory"},{G_DEBUG,MENU_STACK,"Stack and registers"},{G_DEBUG,MENU_NUT_RAM,"Nut RAM editor"},
  {G_HP41,46,"New HP-41 session"},{G_HP41,20,"HP-41 modules"},{G_HP41,MENU_WAND,"Wand..."},
  {G_HP41,48,"Read card…"},{G_HP41,49,"Write card…"},   /* No module named, none is needed */
  {G_HP41,32,"HP-41 ROM page view"},{G_HP41,33,"HP-41 module information"},{G_HP41,34,"HP-41 memory tools"},
  /* Program memory imports and exports .raw programs, and exports them all. */
  {G_HP41,16,"Import DM41 dump"},{G_HP41,17,"Export DM41 dump"},{G_HP41,23,"Import V41 configuration"},
  {G_HP41,24,"Export V41 configuration"},{G_HP41,44,"Keep Time module running while closed"},
  {G_IO,18,"Virtual HP-IL connection"},{G_IO,19,"HP-IL status / disconnect"},{G_IO,31,"Automatic HP-IL IDY frames"},
  {G_IO,22,"Infrared printer UDP"},{G_IO,35,"82143A printer UDP"},{G_IO,36,"82143A printer mode"},
  {G_HELP,MENU_DOCS,"HP documentation"},{G_HELP,MENU_KEYMAP_LABELS,"Show keyboard mappings"},{G_HELP,64,"About"}};   /* 194: the version number, as Win32's Help > About */
 void populateMenu(Menu m,boolean nested){
  Menu[] sections=new Menu[SECTIONS.length];
  SubMenu prefs=null,reset=null;
  for(Object[] entry:MENU){
   int group=(Integer)entry[0],id=(Integer)entry[1];
   if(id==MENU_PREFERENCES||id==MENU_RESET)continue; // drawer placeholders
   int section=group==G_PREF?G_VIEW:group==G_RESET?G_EDIT:group;
   Menu target=m;
   if(nested){
    if(sections[section]==null)sections[section]=m.addSubMenu(section,1000+section,section,SECTIONS[section]);
    target=sections[section];
   }
   if(group==G_PREF){
    if(prefs==null)prefs=target.addSubMenu(G_VIEW,MENU_PREFERENCES,G_VIEW,"Preferences");
    target=prefs;
   }else if(group==G_RESET){
    if(reset==null)reset=target.addSubMenu(G_EDIT,MENU_RESET,G_EDIT,"Reset...");
    target=reset;
   }
   target.add(group,id,group,(String)entry[2]);
  }
  m.findItem(4).setCheckable(true);
  m.findItem(25).setCheckable(true); // A toggle, as Win32 View > Back Faceplate
  m.findItem(44).setCheckable(true).setChecked(getPreferences(0).getBoolean(TimeContinuity.KEEP,true));
  m.findItem(MENU_HOST_CLOCK).setCheckable(true).setChecked(hostClock(getPreferences(0)));
  m.findItem(MENU_ALLOW_BEEP).setCheckable(true);
  m.findItem(55).setCheckable(true).setChecked(getPreferences(0).getBoolean(HAPTIC,false));
  m.findItem(58).setCheckable(true);
  m.findItem(MENU_BLUE_PRINT).setCheckable(true);
  m.findItem(59).setCheckable(true).setChecked(paperFontEnabled());
  m.findItem(60).setCheckable(true);
  m.findItem(MENU_MAGNIFY_DISPLAY).setCheckable(true);
  m.findItem(MENU_LP_NO_SLEEP).setCheckable(true);
  m.findItem(MENU_LP_GUISE).setCheckable(true);
  m.findItem(MENU_HP75_HINTS).setCheckable(true);
  m.findItem(MENU_COMPACT).setCheckable(true);
  m.findItem(MENU_KEYMAP_LABELS).setCheckable(true);
  m.findItem(MENU_DISABLE_PINCH_ZOOM).setCheckable(true).setChecked(pinchZoomDisabled());
  m.findItem(61).setCheckable(true).setChecked(getPreferences(0).getBoolean(FULL_SCREEN,false));
  m.findItem(65).setCheckable(true).setChecked(getPreferences(0).getBoolean(HIDE_MENU_LINK,false));
 m.findItem(MENU_SIDE_PANE).setCheckable(true);
 m.findItem(MENU_SIDE_PANE_LEFT).setCheckable(true);
 }
 /** Hide what does not apply to the current model and hardware, as Win32's
  *  menu_capable() does (native/win32.c), plus Android-only items. */
 void prepareMenu(Menu m){
  if(handle==0)return;
  int caps=capabilities(handle);boolean hp41=(caps&1)!=0,cards=(caps&2)!=0;
  for(int id:new int[]{16,17,20,23,24,32,33,34,46})m.findItem(id).setVisible(hp41);
  /* 147: the 82104A card items are for the 41 series. They move a card's
     program (.raw) in and out of program memory directly, so they work with or without the reader. */
  for(int id:new int[]{48,49})m.findItem(id).setVisible(hp41).setEnabled(hp41);
  m.findItem(MENU_PROGRAM_MEMORY).setVisible(progmemSupported(handle));
  m.findItem(MENU_NUT_RAM).setVisible((caps&CAP_NUT_RAM)!=0);
  m.findItem(MENU_WAND).setVisible((caps&CAP_WAND)!=0);
  /* 148: Firmware and Variant are disabled, not hidden, when there is nothing to choose. */
  m.findItem(56).setEnabled(firmwareCount(handle)>1);
  /* Shown only while a Panamatik firmware runs; one setting for all of them. */
  m.findItem(MENU_ALLOW_BEEP).setVisible(beepSupported(handle)).setChecked(getPreferences(0).getBoolean(ALLOW_BEEP,true));
  m.findItem(MENU_LP_NO_SLEEP).setVisible(lpPresent(handle)).setChecked(getPreferences(0).getBoolean(LP_NO_SLEEP,false));
  m.findItem(MENU_LP_GUISE).setVisible(lpPresent(handle)).setChecked(getPreferences(0).getBoolean(LP_GUISE,true));
  int hp75Grid=hp75ScreenGrid(handle,-1);
  m.findItem(MENU_HP75_GRID).setVisible(hp75Grid>=0);
  m.findItem(MENU_HP75_FONT).setVisible(hp75Grid>=0);
  m.findItem(MENU_HP75_MODULES).setVisible(handle!=0&&hp75Pod(handle)!=-1);
  m.findItem(MENU_HP75_HPIL).setVisible(handle!=0&&hp75Pod(handle)!=-1);
  m.findItem(MENU_HP75_LOAD).setVisible(handle!=0&&hp75Pod(handle)!=-1);
  // The HP-75C's LCD line already fills its glass: Magnify display has no digits to grow.
  m.findItem(MENU_MAGNIFY_DISPLAY).setVisible((caps&CAP_HP75)==0);
  m.findItem(MENU_HP75_HINTS).setVisible(hp75Grid>=0).setChecked(hp75KeyHints(handle,-1)==1);
  m.findItem(MENU_VIRTUAL_KEYBOARD).setVisible((caps&CAP_HP75)!=0);
  m.findItem(62).setEnabled(defaultSkinSelected() && variantLabels(model).length>0 ||
   !faceplatePacs.variants(model,skin).isEmpty());
  m.findItem(51).setVisible((caps&512)!=0&&programLibrary.available());
 m.findItem(90).setVisible(handle!=0 && debugProgramSupported(handle));
 m.findItem(26).setVisible(page!=2&&!sidePaneShowing(PANE_DEBUGGER));
  for(int id:new int[]{6,7,8})m.findItem(id).setVisible(cards);
  boolean inserted=cards && cardRevision(handle)!=0;
  m.findItem(7).setTitle(inserted?"Remove card":"Insert blank card");
  m.findItem(MENU_RECORD_CARD).setVisible(cards).setEnabled(cardWritable(handle));
  m.findItem(MENU_LABEL_CARD).setVisible(cards).setEnabled(inserted);
  m.findItem(42).setVisible(cardLibraryAvailable());
  for(int id:new int[]{9,MENU_SAVE_PAPER,MENU_COPY_PAPER_TEXT,MENU_SAVE_PAPER_TEXT,10})m.findItem(id).setVisible((caps&CAP_PRINTER)!=0);
  /* The HP printer font is offered while the setting is for this model's printer (CAP_PAPER_TEXT):
     a built-in one (the 19C, 91, 92, 95C, 97 and HP-10), where it is the default, or now
      the HP-41's thermal 82143A, where it is an option off by default (its own preference). */
  m.findItem(59).setVisible((caps&CAP_PAPER_TEXT)!=0);
  m.findItem(59).setChecked(paperFontOn());
  m.findItem(MENU_BLUE_PRINT).setVisible((caps&CAP_PRINTER)!=0).setChecked(bluePrintColor());
  for(int id:new int[]{18,19,31})m.findItem(id).setVisible((caps&8)!=0);
  m.findItem(22).setVisible((caps&16)!=0);
  for(int id:new int[]{35,36})m.findItem(id).setVisible((caps&CAP_PRINTER_82143A)!=0);
  /* RAM lives in the debugger's RAM tab now. */
  m.findItem(44).setVisible(hp41&&timeModule(handle));
  m.findItem(MENU_HP41_FONT).setVisible(hp41);
  m.findItem(MENU_HOST_CLOCK).setChecked(hostClock(getPreferences(0)));
  m.findItem(25).setVisible(hasBack).setChecked(page==1||sidePaneShowing(PANE_BACK));
  boolean two=adaptive(handle)&&twoOrientations(handle);
  m.findItem(58).setVisible(two).setChecked(two&&savedLock(model)!=0);
  m.findItem(MENU_ROTATE_ORIENTATION).setVisible(two);
  m.findItem(63).setVisible(overlayAvailable(handle));   // View > Overlay, an HP-41's or a Voyager's adaptive face
  m.findItem(60).setVisible(adaptive(handle)).setChecked(keepProportions());   // Adaptive faces only, as Win32's Keep Proportions
  m.findItem(MENU_MAGNIFY_DISPLAY).setChecked(magnifyDisplay(handle));
  /* The Default faces have a compact view; others gray it. */
  m.findItem(MENU_COMPACT).setEnabled(hasCompact(handle)).setChecked(compact(handle));
  /* The Default faces show the keyboard's keys; others gray it. */
  m.findItem(MENU_KEYMAP_LABELS).setEnabled(hasKeymapLabels(handle)).setChecked(keymapLabels(handle));
  m.findItem(MENU_DOCS).setEnabled(handle!=0&&!docs(handle).isEmpty());
  m.findItem(27).setVisible(page!=0);
  m.findItem(MENU_SIDE_PANE).setVisible(true).setChecked(sidePaneOpen());   /* Every device */
  m.findItem(MENU_SIDE_PANE_LEFT).setVisible(true).setChecked(sidePaneLeft());
  m.findItem(4).setChecked(!running(handle));
  for(int g=1;g<SECTIONS.length;g++){
   MenuItem section=m.findItem(1000+g);if(section==null||section.getSubMenu()==null)continue;
   boolean any=false;SubMenu sub=section.getSubMenu();for(int i=0;i<sub.size();i++)any|=sub.getItem(i).isVisible();
   section.setVisible(any);
  }
 }
 @Override public boolean onCreateOptionsMenu(Menu m){populateMenu(m,true);return true;}
 @Override public boolean onPrepareOptionsMenu(Menu m){prepareMenu(m);hideSettings(m);return super.onPrepareOptionsMenu(m);}
 @Override public boolean onOptionsItemSelected(MenuItem item){
  if(handle==0)return false;
  int id=item.getItemId();
  finishPaste(false);
  if(registerEditor!=null&&registerEditor.dirty()&&Arrays.asList(2,5,6,7,11,14,16,20,23,34,40,41,42,48,50,51,MENU_PASTE_X).contains(id)){
   registerEditor.resolve(item.getTitle().toString(),()->dispatchOptionsItem(item));return true;
  }
  return dispatchOptionsItem(item);
 }
 private boolean dispatchOptionsItem(MenuItem item){if(handle==0)return false;switch(item.getItemId()){
  /* Registers is the debugger screen's first tab now. */
  case 45:copyDisplay();break;
  case 52:copyDisplayValue();break;
  case 53:copyDisplayImage();break;
  case MENU_HOST_CLOCK:{boolean on=!hostClock(getPreferences(0));
   getPreferences(0).edit().putBoolean(HOST_CLOCK,on).apply();hostClocks(on?1:0);item.setChecked(on);
   message(on?"The HP-41 and HP-75 clocks are set from the device.":"The HP-41 and HP-75 clocks are not set from the device.");break;}
  case 44:{boolean keep=!getPreferences(0).getBoolean(TimeContinuity.KEEP,true);getPreferences(0).edit().putBoolean(TimeContinuity.KEEP,keep).apply();item.setChecked(keep);
   message(keep?"The HP-41 Time module clock keeps running while the app is closed.":"Time spent with the app closed is no longer added to the HP-41 clock. Background time is still added.");break;}
  case 42:openCardLibrary();break;
  case MENU_HP75_GRID:{
   int grid=hp75ScreenGrid(handle,-1);if(grid<0)break;
   dialogs.builder().setTitle("Large Screen grid")
    .setSingleChoiceItems(HP75_GRIDS,grid-1,(d,index)->{hp75ScreenGrid(handle,index+1);if(view!=null)view.invalidate();d.dismiss();})
    .setNegativeButton("Cancel",null).show();break;
  }
  case MENU_HP41_FONT:{
   String[] fonts=hp41FontNames();
   dialogs.builder().setTitle("HP-41 display font")
    .setSingleChoiceItems(fonts,hp41Font(handle,-1),(d,index)->{hp41Font(handle,index);
     getPreferences(0).edit().putString(HP41_DISPLAY_FONT,fonts[index]).apply();if(view!=null)view.invalidate();d.dismiss();})
    .setNegativeButton("Cancel",null).show();break;
  }
  case MENU_HP75_FONT:{
   String[] fonts=hp75ScreenFontNames();
   dialogs.builder().setTitle("Large Screen font")
    .setSingleChoiceItems(fonts,hp75ScreenFont(handle,-1),(d,index)->{hp75ScreenFont(handle,index);
     getPreferences(0).edit().putString(HP75_SCREEN_FONT,fonts[index]).apply();if(view!=null)view.invalidate();d.dismiss();})
    .setNegativeButton("Cancel",null).show();break;
  }
  case MENU_HP75_MODULES:hp75ModulesDialog();break;
  case MENU_HP75_HPIL:hp75HpilDialog();break;
  case MENU_HP75_LOAD:startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),REQUEST_HP75_LOAD);break;
  case MENU_VIRTUAL_KEYBOARD:toggleVirtualKeyboard();break;
  case MENU_HP75_HINTS:{
   int on=hp75KeyHints(handle,-1);if(on<0)break;
   hp75KeyHints(handle,on==1?0:1);item.setChecked(on!=1);if(view!=null)view.invalidate();break;
  }
  case 36:{
   int mode=printerMode(handle,-1);if(mode<0){message("Load the 82143A printer module first.");break;}
   int[] modes={0,2,1};int selected=mode==0?0:mode==2?1:2;
   dialogs.builder().setTitle("82143A physical mode switch")
    .setSingleChoiceItems(new String[]{"Manual (MAN)","Normal (NORM)","Trace (TRACE)"},selected,(d,index)->{printerMode(handle,modes[index]);d.dismiss();})
    .setNegativeButton("Cancel",null).show();break;
  }
  case 34:memoryTools();break;
  case 32:case 33:{TextView report=new TextView(this);report.setTypeface(Typeface.MONOSPACE);report.setTextSize(12);report.setTextIsSelectable(true);report.setText(moduleInfo(handle,item.getItemId()==33));ScrollView container=new ScrollView(this);container.addView(report);dialogs.builder().setTitle(item.getItemId()==33?"Module information":"ROM pages").setView(container).setPositiveButton("Close",null).show();break;}
  case 31:{int idy=hpilAutoIdy(handle,-1);if(idy<0){message("Load the HP-IL module first.");break;}dialogs.builder().setTitle("Automatic HP-IL IDY frames").setSingleChoiceItems(new String[]{"Enabled","Disabled"},idy!=0?0:1,(d,index)->{hpilAutoIdy(handle,index==0?1:0);d.dismiss();}).setNegativeButton("Cancel",null).show();break;}
  case 30:{
   float[] ratios=SPEED_RATIOS;String[] labels=SPEED_LABELS;
   float current=savedSpeed(model);int selected=2;for(int i=0;i<ratios.length;i++)if(ratios[i]==current)selected=i;
   LinearLayout menu=new LinearLayout(this);menu.setOrientation(LinearLayout.VERTICAL);
   RadioGroup speeds=new RadioGroup(this);
   menu.addView(speeds);
   ScrollView scroll=new ScrollView(this);scroll.addView(menu);
   AlertDialog dialog=dialogs.builder().setTitle("Emulation speed")
     .setView(scroll).setNegativeButton("Close",null).create();
   for(int i=0;i<labels.length;i++){
    float ratio=ratios[i];RadioButton button=new RadioButton(this);
    button.setText(labels[i]);speeds.addView(button);button.setChecked(i==selected);
    button.setOnClickListener(v->{if(!dialogs.current(dialog))return;setSpeed(handle,ratio);getPreferences(0).edit().putFloat(speedPref(model),ratio).apply();dialog.dismiss();});
   }
   dialog.show();break;
  }
  /* Step multiple and trace are in the Debugging tab. */
 case 1:dialogs.builder().setTitle("Calculator").setItems(displayModels(),(d,w)->{
  String next=models[w];
  if(next.equals(model))select(next);else beforeLeaving("opening the "+calculatorName(next),()->select(next));
 }).show();break;
  case 2:saveState();break;
  case MENU_SAVE_STATE_AS:saveStateAs();break;
  case MENU_OPEN_STATE:openStateDialog();break;
  case 3:{File kept=savedStateFile(model);if(!kept.isFile())kept=new File(statePath());if(kept.isFile())openState(kept);break;}
  case 4:paused=running(handle);pause(handle,paused);item.setChecked(paused);if(page==2)refreshDebugger();break;
  case 5:dialogs.builder().setMessage("Reset calculator?").setPositiveButton("Reset",(d,w)->{reset(handle);closeSessionDialogs();cardLibrary.clearActive(model);}).setNegativeButton("Cancel",null).show();break;
  case MENU_FACTORY_RESET:beforeClearing("resetting the calculator",this::factoryResetDialog);break;
  case MENU_PASTE_X:pasteFromClipboard();break;
  case 6:startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),100);break;
  case MENU_RECORD_CARD:if(!card(handle,null,4))message("Set W/PRGM and use a writable card with the reader idle.");break;
  case MENU_LABEL_CARD:labelInsertedCard();break;
  case 7:
   if(cardRevision(handle)!=0)insertCard(null,3);
   else confirmCard(null,()->insertCard(null,1));
   break;
  case 8:
   // Model 65 exports plain-text program cards (.prog); all others use the XML format.
   // The .prog card goes out as application/octet-stream: as text/plain, the documents provider
   // would name it card.prog.txt (it adds the extension of the type when the name's doesn't match).
   boolean text=model.equals("65");
   if(card(handle,new File(getCacheDir(),text?"returned-card.prog":"returned-card.xml").getPath(),2))startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType(text?"application/octet-stream":"application/xml").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,text?"card.prog":"card.xml"),101);
   else message("No completed card to save.");break;
  case 9:{
   if(paneRoute(PANE_PRINTER))break;
   showPaper(false);break;
  }
  case 20:if(!paneRoute(PANE_MODULES)&&page!=PANE_MODULES)modules.show();break;
  case MENU_WAND:if(!paneRoute(PANE_WAND))showPage(PANE_WAND);break;
  case 48:readCard41();break;
  case 51:if(!paneRoute(PANE_LIBRARY))programLibrary.show();break;
  case MENU_STACK:if(!paneRoute(PANE_STACK))showPage(PANE_STACK);break;
  case MENU_NUT_RAM:if(!paneRoute(PANE_NUT_RAM))showPage(PANE_NUT_RAM);break;
  case MENU_PROGRAM_MEMORY:if(!paneRoute(PANE_PROGRAMS)&&page!=PANE_PROGRAMS)programMemory.show();break;
  case 49:writeCard41();break;
  case 46:beforeClearing("starting a new HP-41 session",this::newSessionDialog);break;
  case 18:
   LinearLayout fields=new LinearLayout(this);fields.setOrientation(LinearLayout.VERTICAL);fields.setPadding(24,8,24,8);
   EditText peer=new EditText(this);peer.setHint("Peer IPv4 address");peer.setText("127.0.0.1");fields.addView(peer);
   EditText out=new EditText(this);out.setHint("Outgoing TCP port");out.setInputType(2);out.setText("60001");fields.addView(out);
   EditText in=new EditText(this);in.setHint("Incoming TCP port");in.setInputType(2);in.setText("60000");fields.addView(in);
   dialogs.builder().setTitle("Virtual HP-IL").setView(fields).setPositiveButton("Connect",(d,w)->{
    try{int op=Integer.parseInt(out.getText().toString()),ip=Integer.parseInt(in.getText().toString());if(!hpilConnect(handle,peer.getText().toString(),op,ip))message("Cannot connect. Load the HP-IL module and check the IPv4 address and ports.");}
    catch(NumberFormatException ex){message("Enter valid TCP port numbers.");}
   }).setNegativeButton("Cancel",null).show();break;
  case 23:startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),107);break;
  case 24:exportV41Bundle();break;
  case 22:case 35:{
   boolean thermal=item.getItemId()==35;
   android.widget.LinearLayout irFields=new android.widget.LinearLayout(this);irFields.setOrientation(1);irFields.setPadding(32,16,32,16);
   android.widget.EditText host=new android.widget.EditText(this);host.setHint("Printer IPv4 address");host.setText("127.0.0.1");irFields.addView(host);
   android.widget.EditText port=new android.widget.EditText(this);port.setHint("UDP port");port.setInputType(2);port.setText("5025");irFields.addView(port);
   dialogs.builder().setTitle(thermal?"82143A printer UDP":"Infrared printer UDP").setMessage(thermal?thermalStatus(handle):infraredStatus(handle)).setView(irFields).setPositiveButton("Connect",(d,w)->{try{if(!(thermal?thermalConnect(handle,host.getText().toString(),Integer.parseInt(port.getText().toString())):infraredConnect(handle,host.getText().toString(),Integer.parseInt(port.getText().toString()))))message("Load the matching printer module and enter a valid IPv4 address and port.");}catch(NumberFormatException ex){message("Invalid UDP port.");}}).setNegativeButton("Disconnect",(d,w)->{if(thermal)thermalDisconnect(handle);else infraredDisconnect(handle);}).setNeutralButton("Close",null).show();break;}
  case 19:dialogs.builder().setTitle("HP-IL").setMessage(hpilStatus(handle)).setPositiveButton("Close",null).setNegativeButton("Disconnect",(d,w)->hpilDisconnect(handle)).show();break;
  case 16:startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),105);break;
  case 17:
   if(dump(handle,new File(getCacheDir(),"dump.d41").getPath(),true))startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"dump.d41"),106);
   else message("Cannot export this calculator as a DM41 dump.");break;
  /* Disassembly and RAM live in the debugger's tabs. */
  case MENU_SAVE_PAPER:exportPaper();break;
  case MENU_COPY_PAPER_TEXT:copyPaperText();break;
  case MENU_SAVE_PAPER_TEXT:savePaperText();break;
  case 10:confirmPaperTear(null);break;
  case 11:dialogs.builder().setTitle("HP-41 module").setItems(new String[]{"82143A printer","82160A HP-IL","82242A infrared printer","Choose MOD file…"},(d,w)->{
   if(w==3)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),102);
   else{
    String error=moduleLoadChecked(handle,new File(getFilesDir(),"modules/"+(w==0?"82143a.mod":w==1?"HPIL.MOD":"IR-PRINT.MOD")).getPath());
    if(error!=null)message(error);else modulesChanged();
   }
  }).show();break;
  case 25:if(paneRoute(PANE_BACK))break;showPage(page==1?0:1);break;
  case 58:if(handle!=0&&adaptive(handle)&&twoOrientations(handle)){
   char lock=savedLock(model)!=0?0:(char)visibleFaceOrientation(handle);
   manualFaceOrientation=0;
   saveOrientationLock(lock);
   item.setChecked(lock!=0);
   updateFaceOrientation(lock);
  }break;
  case MENU_ROTATE_ORIENTATION:if(handle!=0&&adaptive(handle)&&twoOrientations(handle)){
   char next=visibleFaceOrientation(handle)=='L'?'P':'L';
   if(savedLock(model)!=0)saveOrientationLock(next);
   else{
    manualFaceOrientation=next;
    manualScreenOrientation=getResources().getConfiguration().orientation;
   }
   updateFaceOrientation(next);
  }break;
  case 54:pinCalculator(model);break;
  case 55:{boolean on=!getPreferences(0).getBoolean(HAPTIC,false);getPreferences(0).edit().putBoolean(HAPTIC,on).apply();item.setChecked(on);
   if(on)keyHaptic(view);break;}
  case MENU_DISABLE_PINCH_ZOOM:{
   boolean disabled=!pinchZoomDisabled();
   getPreferences(0).edit().putBoolean(DISABLE_PINCH_ZOOM,disabled).apply();
   item.setChecked(disabled);break;
  }
  case 61:{boolean full=!getPreferences(0).getBoolean(FULL_SCREEN,false);getPreferences(0).edit().putBoolean(FULL_SCREEN,full).apply();
   item.setChecked(full);applySystemBars();break;}   // Remembered, immersive
  case 65:{boolean hide=!menuLinkHidden();getPreferences(0).edit().putBoolean(HIDE_MENU_LINK,hide).apply();
   item.setChecked(hide);applyMenuLinkVisibility();
   if(hide&&pausedToast!=null)pausedToast.cancel();
   if(hide)Toast.makeText(this,"The menu is now opened by swiping in from the left edge.",Toast.LENGTH_LONG).show();break;}
  case 60:{boolean keep=!keepProportions();   // Per model and orientation
   getPreferences(0).edit().putBoolean(PROPORTIONS+model+"/"+faceOrientation(),keep).apply();
   item.setChecked(keep);view.requestLayout();view.invalidate();break;}
  case MENU_MAGNIFY_DISPLAY:{
   boolean on=!magnifyDisplay(handle);
   setMagnifyDisplay(handle,on);
   getPreferences(0).edit().putBoolean(MAGNIFY_DISPLAY+model+"/"+shownOrientation(handle),on).apply();
   item.setChecked(on);
   view.invalidate();
   break;
  }
  case MENU_COMPACT:{
   if(!hasCompact(handle))break;
   boolean on=!compact(handle);
   setCompact(handle,on);
   getPreferences(0).edit().putBoolean(COMPACT_MODE+model,on).apply();
   item.setChecked(on);
   view.requestLayout();
   view.invalidate();
   break;
  }
  case MENU_KEYMAP_LABELS:{
   if(!hasKeymapLabels(handle))break;
   boolean on=!keymapLabels(handle);
   setKeymapLabels(handle,on);
   getPreferences(0).edit().putBoolean(KEYMAP_LABELS+model,on).apply();
   item.setChecked(on);
   view.invalidate();
   break;
  }
  case MENU_BLUE_PRINT:{
   boolean blue=!bluePrintColor();
   getPreferences(0).edit().putBoolean(BLUE_PRINT_COLOR,blue).apply();
   item.setChecked(blue);
   view.invalidate();
   if(printerPane!=null)printerPane.image.invalidate();
   if(pagerPrinter!=null)pagerPrinter.image.invalidate();
   break;
  }
  case 59:{boolean font=!paperFontOn();   // As Win32's Settings > Style > Printer paper
   /* The choice is the open printer's own: the built-in printers' style, or the HP-41's 82143A option. */
   if((capabilities(handle)&CAP_PAPER_FONT_OPTIONAL)!=0)getPreferences(0).edit().putBoolean(PAPER_FONT_41,font).apply();
   else getPreferences(0).edit().putBoolean(PAPER_FONT,font).apply();
   item.setChecked(font);
   view.forgetPaperCaches();view.invalidate();
   if(sidePaneShowing(PANE_PRINTER)&&printerPane!=null){printerPane.revision=null;printerPane.refresh();}
   if(pagerPrinter!=null){pagerPrinter.revision=null;pagerPrinter.refresh();}
   break;}
  case 90:if(!paneRoute(PANE_PROGRAM_DEBUGGER))showPage(PANE_PROGRAM_DEBUGGER);break;
  case 26:
   if(paneRoute(PANE_DEBUGGER)){if(debugPaneScreen!=null)debugPaneScreen.select(DebugScreen.TAB_EXECUTION);}
   else {showPage(2);debugScreen.select(DebugScreen.TAB_EXECUTION);}
   break;
  case 27:showPage(0);break;
  case MENU_SIDE_PANE_LEFT:{getPreferences(0).edit().putBoolean(SIDE_PANE_LEFT,!sidePaneLeft()).apply();arrangeSplit();break;}
  case MENU_SIDE_PANE:{boolean open=!sidePaneOpen();   /* Offered on every device */
   getPreferences(0).edit().putBoolean(SIDE_PANE,open).apply();applySidePane();break;}
  case 40:chooseSkin();break;
  case 56:chooseFirmware();break;
  case MENU_ALLOW_BEEP:{
   boolean on=!getPreferences(0).getBoolean(ALLOW_BEEP,true);
   getPreferences(0).edit().putBoolean(ALLOW_BEEP,on).apply();
   applyBeepPreference();item.setChecked(on);break;}
  case MENU_LP_NO_SLEEP:{boolean on=!getPreferences(0).getBoolean(LP_NO_SLEEP,false);
   getPreferences(0).edit().putBoolean(LP_NO_SLEEP,on).apply();lpKeepAwake(on);item.setChecked(on);
   message(on?"Sleep mode off: the calculator stays on.":"Sleep mode on.");break;}
  case MENU_LP_GUISE:{boolean on=!getPreferences(0).getBoolean(LP_GUISE,true);
   getPreferences(0).edit().putBoolean(LP_GUISE,on).apply();lpGuise(on);item.setChecked(on);
   if(lpGuiseUpdate(handle))view.invalidate();break;}
  case 62:chooseVariant();break;
  case 63:chooseOverlay();break;
  case 41:startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("application/zip").addCategory(Intent.CATEGORY_OPENABLE),110);break;
  case 64:aboutDialog();break;   /* 194 */
  case MENU_SETTINGS:showSettings();break;
  case MENU_DOCS:docsDialog(0,"HP documentation");break;
  default:return super.onOptionsItemSelected(item);
 }return true;}
 private void memoryTools(){
  paused=true;pause(handle,true);
  dialogs.builder().setTitle("HP-41 memory tools (paused)")
   .setItems(new String[]{"Read / write RAM register","Set / clear flag","Edit ALPHA","Flags and extended-memory files","Repair program checksum","RAM blocks"},(d,index)->{
    if(index==5){
     LinearLayout content=new LinearLayout(this);content.setOrientation(LinearLayout.VERTICAL);
     CheckBox hide=new CheckBox(this);hide.setText("Hide empty registers");hide.setChecked(true);content.addView(hide);
     TextView text=new TextView(this);text.setTypeface(Typeface.MONOSPACE);text.setTextSize(12);text.setTextIsSelectable(true);text.setText(memoryAction(handle,9,0,0,null));
     ScrollView scroll=new ScrollView(this);scroll.addView(text);content.addView(scroll,new LinearLayout.LayoutParams(-1,getResources().getDisplayMetrics().heightPixels/2));
     hide.setOnCheckedChangeListener((button,checked)->text.setText(memoryAction(handle,checked?9:8,0,0,null)));
     dialogs.builder().setTitle("RAM blocks").setView(content).setPositiveButton("Close",null).show();return;
    }
    if(index==3){TextView text=new TextView(this);text.setTypeface(Typeface.MONOSPACE);text.setTextIsSelectable(true);text.setText(memoryAction(handle,0,0,0,null));ScrollView scroll=new ScrollView(this);scroll.addView(text);dialogs.builder().setTitle("Memory report").setView(scroll).setPositiveButton("Close",null).show();return;}
    LinearLayout fields=new LinearLayout(this);fields.setOrientation(LinearLayout.VERTICAL);fields.setPadding(24,8,24,8);
    EditText address=new EditText(this);address.setSingleLine();address.setHint(index==1?"Flag (decimal 0–55)":index==4?"File header register (hex)":"RAM address (hex)");
    address.setTag(CalculatorDialogs.DESTINATION);
    EditText value=new EditText(this);value.setSingleLine();value.setHint("56-bit value (hex, up to 14 digits)");
    if(index==2){value.setHint("ALPHA (up to 24 ASCII characters)");value.setText(memoryAction(handle,7,0,0,null));fields.addView(value);}
    else{fields.addView(address);if(index==0)fields.addView(value);}
    AlertDialog.Builder dialog=dialogs.builder().setTitle(index==0?"RAM register":index==1?"Flag":index==2?"ALPHA":"Repair checksum").setView(fields).setNegativeButton("Cancel",null);
    dialog.setPositiveButton(index==1?"Set":index==4?"Repair":"Write",(confirm,which)->{
     try{
      int at=index==2?0:parseMemoryAddress(address.getText().toString(),index==1);
      long number=0;if(index==0){String raw=value.getText().toString().trim();if(!raw.matches("[0-9a-fA-F]{1,14}"))throw new NumberFormatException();number=Long.parseLong(raw,16);}
      message(memoryAction(handle,index==0?2:index==1?3:index==2?5:6,at,number,index==2?value.getText().toString():null));
     }catch(NumberFormatException ex){message("Enter a valid address and value within the displayed limits.");}
    });
    if(index==0||index==1)dialog.setNeutralButton(index==0?"Read":"Clear",(confirm,which)->{try{int at=parseMemoryAddress(address.getText().toString(),index==1);message(memoryAction(handle,index==0?1:4,at,0,null));}catch(NumberFormatException ex){message("Enter a valid address or flag number.");}});
    dialog.show();
   }).setNegativeButton("Close",null).show();
 }
 private int parseMemoryAddress(String input,boolean flag){
  String text=input.trim();if(!text.matches(flag?"[0-9]{1,2}":"[0-9a-fA-F]{1,3}"))throw new NumberFormatException();
  int address=Integer.parseInt(text,flag?10:16);if(address>(flag?55:1023))throw new NumberFormatException();return address;
 }
 private void exportV41Bundle(){
  File directory=null;
  try{
   directory=V41Bundle.newDirectory(getCacheDir());
   if(!lod(handle,new File(directory,"calculator.lod").getPath(),true))throw new IOException("Cannot export this configuration. Pause at an instruction boundary and use a supported HP-41 configuration.");
   V41Bundle.write(directory,new File(getCacheDir(),"export-v41.zip"));
   startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/zip").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"calculator-v41.zip"),108);
  }catch(IOException ex){message(ex.getMessage());}
  finally{if(directory!=null)V41Bundle.deleteDirectory(directory);}
 }
 private void importV41(File source)throws IOException{
  File directory=null,backup=null;boolean imported=false;
  try{
   File configuration=source;
   if(V41Bundle.isZip(source)){
    directory=V41Bundle.newDirectory(getFilesDir());configuration=V41Bundle.extract(source,directory);
   }else if(source.length()>1024*1024)throw new IOException("LOD file too large");
   backup=keepFront();
   imported=lod(handle,configuration.getPath(),false);
   if(imported){closeSessionDialogs();openedState=null;if(backup!=null)pendingBackups.add(backup);modulesChanged();showStateNotice(stateNotice());}
   if(!imported){String why=lodError();throw new IOException("Cannot import configuration. Select the matching HP-41 model and include its modules. The current calculator was preserved."+(why.isEmpty()?"":"\n\n"+why));}
  }finally{
   if(backup!=null&&!imported)backup.delete();
   if(directory!=null&&!imported)V41Bundle.deleteDirectory(directory);
  }
 }
 /** HP-41 program catalog: choose a program and save it as a .raw dump. */
 void programCatalog(String title){
  pause(handle,true);String[] names=programNames(handle);
  if(names==null||names.length==0){pause(handle,paused);message("No complete HP-41 user programs are available.");return;}
  AlertDialog catalog=dialogs.builder().setTitle(title).setItems(names,(d,index)->{
   if(exportProgram(handle,new File(getCacheDir(),"programs.raw").getPath(),index))startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"program.raw"),104);
   else message("Cannot export this program.");
  }).setNegativeButton("Cancel",null).create();catalog.setOnDismissListener(d->{if(dialogs.current(d))pause(handle,paused);});catalog.show();
 }
 /** 82104A Read card for program card dumps (.raw), as on Win32. */
 void pickHp41DataTrack(){
  startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),116);
 }
 void recordHp41DataTrack(){
  String result=hp41DataTrack(handle,new File(getCacheDir(),"hp41-data-track.xml").getPath(),true);
  modules.say(result.substring(1));
  if(result.startsWith("1"))
   startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/xml")
    .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"data-track.xml"),117);
  else message(result.substring(1));
 }
 private long confirmedCardTarget;
 void readCard41(){
  if(handle==0||(capabilities(handle)&1)==0)return;
  String warning=cardWarning41(handle);
  confirmCard("Read card",warning,"Choose file…",()->{
   confirmedCardTarget=warning==null?0:handle;
   startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),113);
  });
 }
 private void readPickedCard41(Intent data){
  File raw=new File(getCacheDir(),"card-read.raw");
  try(InputStream in=pickedInput(data);OutputStream out=new FileOutputStream(raw)){
   byte[] b=new byte[8192];int n,total=0;while((n=in.read(b))!=-1){total+=n;if(total>1024*1024)throw new IOException("File too large for a program card dump");out.write(b,0,n);}
  }catch(IOException|SecurityException ex){message("Cannot access the selected file. "+ex.getMessage());return;}
  finishReadCard41(raw);
 }
 void finishReadCard41(File raw){
  String[] result=cardRead41(handle,raw.getPath());
  if(result==null||result.length!=2){message("The program could not be added to memory.");return;}
  modules.say(result[1]);
  if(result[0].equals("error")||result[0].equals("foreign"))message(result[1]);
  else{Toast.makeText(this,result[1],Toast.LENGTH_SHORT).show();}
  if(!result[0].equals("error")){cardLibrary.clearActive(model);cardChanged();}
 }
 /** Write card: one program is saved at once; with several, choose first. */
 void writeCard41(){
  if(handle==0||(capabilities(handle)&1)==0)return;
  String[] names=programNames(handle);
  if(names==null||names.length==0){message("There are no programs in memory to write to a card.");return;}
  if(names.length>1){programCatalog("Write card: choose a program");return;}
  if(exportProgram(handle,new File(getCacheDir(),"programs.raw").getPath(),0))startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"card.raw"),104);
  else message("The card dump could not be written.");
 }
 static String decodeProgramListing(byte[] bytes)throws java.io.IOException{
  java.nio.charset.Charset encoding=java.nio.charset.StandardCharsets.UTF_8;
  if(bytes.length>=2 && (((bytes[0]&255)==255 && (bytes[1]&255)==254)
                        || ((bytes[0]&255)==254 && (bytes[1]&255)==255)))
   encoding=java.nio.charset.StandardCharsets.UTF_16;
  try{return encoding.newDecoder().decode(java.nio.ByteBuffer.wrap(bytes)).toString();}
  catch(java.nio.charset.CharacterCodingException ex){throw new java.io.IOException("Invalid Unicode in program listing.",ex);}
 }
 /** The Program Library (books for this calculator, CLEAR PRGM question). */
 final ProgramLibrary programLibrary=new ProgramLibrary(this);
 final ProgramMemory programMemory=new ProgramMemory(this);
 AlertDialog listingResult;
 /** Result of a library load (status via programStatus). */
 void showLoadResult(String result){
  boolean ok=programStatus()==0;
  if(view!=null)view.invalidate();if(page==2)refreshDebugger();
  TextView body=new TextView(this);body.setTextIsSelectable(true);body.setPadding(dp(20),dp(12),dp(20),dp(8));
  String readback=ok?"":programReadback();
  body.setText(readback.isEmpty()?result:result+"\n\nRead back from the calculator:\n"+readback);
  if(!ok)body.setTypeface(Typeface.MONOSPACE);
  ScrollView scroll=new ScrollView(this);scroll.addView(body);
  listingResult=dialogs.builder().setTitle(ok?"Program loaded":"Program not loaded").setView(scroll).setPositiveButton("OK",null).show();
 }
 /** The name the document picker shows for uri, or null. */
 String displayName(android.net.Uri uri){
  try(android.database.Cursor c=getContentResolver().query(uri,new String[]{android.provider.OpenableColumns.DISPLAY_NAME},null,null,null)){
   if(c!=null&&c.moveToFirst())return c.getString(0);
  }catch(RuntimeException ex){}
  String last=uri.getLastPathSegment();return last;
 }
 void pickModuleFile(){startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),112);}
 /** After a module change, synchronize the tools with the attached hardware. */
void openCardLibrary(){
 if(cardLibraryAvailable()&&!paneRoute(PANE_CARDS))cardLibrary.showPacs();
}
void modulesChanged(){
  cardLibrary.clearActive(model);
  cardLibrary.modulesChanged();
  programLibrary.modulesChanged();
  invalidateOptionsMenu();
  modules.refresh();   /* The view may be showing in the pane or a page */
  if((capabilities(handle)&CAP_WAND)==0){
   wandPanel=null;
   if(getPreferences(0).getInt(SIDE_PANE_TOOL,0)==PANE_WAND)sidePaneSelected(0);
  }else if(wandPanel!=null)wandPanel.refresh();
  if(sidePane!=null)sidePane.refreshTabs();
  if(sidePaneShowing(PANE_PRINTER)){printerPane.revision=null;printerPane.refresh();}
  else printerPane=null;
  if(page!=0&&pageTool(page)==null)showPage(0);
  if(pagerPrinter!=null){pagerPrinter.revision=null;pagerPrinter.refresh();}
  if(page==PANE_DEBUGGER)refreshDebugger();
  if(view!=null)view.invalidate();
 }
 private void factoryResetDialog(){
  final long current=handle;
  final String target=model;
  if(current==0)return;
  AlertDialog dialog=dialogs.builder().setTitle("Factory reset")
   .setMessage("Clear the "+calculatorName(target)+"’s programs, registers and plug-in modules?\n\n"+
    "The current firmware, appearance and other calculators’ saved sessions are kept.")
   .setPositiveButton("Reset",(d,w)->{
    if(!resumed)return;
    if(!saveAutomatic(false,true)){
     message("Factory reset could not save a fresh state. Release any key, finish any card transaction, "+
      "and check available storage. Your calculator and saved state were kept.");
     return;
    }
    android.content.SharedPreferences prefs=getPreferences(0);
    TimeContinuity.Stamp stamp=readStamp(prefs);
    if(stamp!=null&&target.equals(stamp.model)){
     android.content.SharedPreferences.Editor editor=prefs.edit();
     clearStamp(editor);editor.commit();
    }
    view.clearVirtual();
    followCalculator();
    modulesChanged();
    view.forgetPaperCaches();view.invalidate();
    tickLast=System.nanoTime();
    refreshDebugger();
   }).setNegativeButton("Cancel",null).show();
  dialog.getButton(AlertDialog.BUTTON_NEGATIVE).requestFocus();
 }
 /** V41 File/New: clear memory and ask whether to remove the plug-in modules. */
 void newSessionDialog(){
  dialogs.builder().setTitle("New HP-41 session").setMessage("Calculator memory will be cleared. Remove the plug-in modules too?")
   .setPositiveButton("Remove modules",(d,w)->newSession(true)).setNeutralButton("Keep modules",(d,w)->newSession(false))
   .setNegativeButton("Cancel",null).show();
 }
 private void newSession(boolean remove){
  if(!hp41New(handle,remove))message("Cannot start a new session: a module file is unavailable. Nothing changed.");
  else{followCalculator();modulesChanged();}
 }
 private void confirmPaperTear(Runnable afterClear){
  if(handle==0)return;
  dialogs.builder().setMessage("Tear off the printed paper?")
   .setNegativeButton("Cancel",null).setPositiveButton("Tear off",(dialog,which)->{
    clearPaper(handle);
    if(afterClear!=null)afterClear.run();
   }).show();
 }
 /** The HP-75C's modules: each change turns the HP-75 off and on again (native/hp75_ports.c). */
 private void hp75ModulesDialog(){
  if(handle==0||hp75Pod(handle)==-1)return;
  String[] bundled=hp75Modules(handle);if(bundled==null)bundled=new String[0];
  int pod=hp75Pod(handle);
  String[] rows=new String[5];
  for(int port=1;port<=3;port++){
   String file=hp75Port(handle,port),label=file==null||file.isEmpty()?"Empty":new File(file).getName();
   for(String b:bundled){String[] f=b.split("\t",2);if(f.length==2&&f[0].equals(file))label=f[1];}
   if(port==3&&pod>0)label="Expansion Pod";
   rows[port-1]="Port "+port+": "+label;
  }
  rows[3]="Memory slot: "+(hp75Ram(handle)==1?"8 KB memory module (24 KB)":"empty (16 KB built in)");
  rows[4]="Expansion Pod: "+(pod>0?pod+" KB electronic disc, in port 3":pod==-2?"its ROM is missing":"not attached");
  final String[] mods=bundled;
  deviceTool=this::hp75ModulesDialog;
  deviceDialog=dialogs.builder().setTitle("HP-75 modules")
   .setItems(rows,(d,which)->{
    if(which<3){
     int port=which+1;
     if(port==3&&hp75Pod(handle)>0){message("The Expansion Pod is in port 3. Take the Pod away first.");return;}
     String[] names=new String[mods.length+1];names[0]="Empty";
     for(int i=0;i<mods.length;i++){String[] f=mods[i].split("\t",2);names[i+1]=f.length==2?f[1]:f[0];}
     dialogs.builder().setTitle("Port "+port)
      .setItems(names,(d2,i)->{
       String selected=i==0?"":mods[i-1].split("\t",2)[0];
       Runnable change=()->hp75ModuleResult(hp75PortSet(handle,port,selected),
         i==0?"Port "+port+" is empty.":names[i]+" is in port "+port+".");
       if(selected.equals("DIAG75.BIN"))dialogs.builder().setTitle("Start the Diagnostic ROM?")
        .setMessage("The Diagnostic ROM takes over the calculator and uses its memory for tests. Removing it restores the memory from before the tests.")
        .setPositiveButton("Start",(d3,j)->change.run()).setNegativeButton("Cancel",null).show();
       else change.run();
      })
      .setNegativeButton("Cancel",null).show();
    }else if(which==3){
     boolean in=hp75Ram(handle)!=1;
     if(in)hp75ModuleResult(hp75RamSet(handle,true),"The 8 KB memory module is in: 24 KB of memory.");
     else dialogs.builder().setTitle("Take the memory module out?")
      .setMessage("The HP-75 loses its memory, as a real one does: its programs and files are cleared.")
      .setPositiveButton("Take out",(d2,i)->hp75ModuleResult(hp75RamSet(handle,false),"The memory module is out: 16 KB of memory, cleared."))
      .setNegativeButton("Cancel",null).show();
    }else{
     int now=hp75Pod(handle);
     if(now==-2){message("The Expansion Pod's ROM (EXPPOD.BIN) is not installed.");return;}
     int[] sizes={0,32,64};
     dialogs.builder().setTitle("Expansion Pod (HP 82718A)")
      .setSingleChoiceItems(new String[]{"Not attached","32 KB electronic disc","64 KB electronic disc"},now==64?2:now==32?1:0,(d2,i)->{
       d2.dismiss();
       int kb=sizes[i];if(kb==now)return;
       Runnable apply=()->hp75ModuleResult(hp75PodSet(handle,kb),kb>0?"The Expansion Pod is attached in port 3 with "+kb+" KB. INITIALIZE \":XMEM\" prepares its disc.":"The Expansion Pod is away: port 3 is empty.");
       if(now>0)dialogs.builder().setTitle("Change the Expansion Pod?")
        .setMessage("The files on its electronic disc (\":XMEM\") are lost. The HP-75's own memory is kept.")
        .setPositiveButton("Change",(d3,j)->apply.run()).setNegativeButton("Cancel",null).show();
       else apply.run();
      })
      .setNegativeButton("Cancel",null).show();
    }
   })
   .setNegativeButton("Close",null).show();
 }
 private void hp75ModuleResult(String why,String done){
  if(view!=null)view.invalidate();
  message(why==null||why.isEmpty()?done:why);
 }
 private void message(String text){dialogs.builder().setMessage(text).setPositiveButton("OK",null).show();}
 /* Calculator > HP-75 HP-IL devices (doc/native/hp75.md): the loop in order, HDRIVE1,
    HDRIVE2, the printer and DOSLINK; either drive can be taken off the loop. A drive's image is a copy in this app's storage
    (Mount image… copies a file in, Export image… copies it out); DOSLINK, off until
    turned on, reads a chosen input file and writes an output to save. A change
    applies at once, to this HP-75 and every one opened after. */
 static final int HP75_DISC=1,HP75_PRINTER=2,HP75_DOSLINK=4,HP75_DISC2=8;
 static final int REQUEST_HP75_MOUNT=130,REQUEST_HP75_MOUNT_RO=131,REQUEST_HP75_EXPORT=132,REQUEST_HP75_DOS_IN=133,REQUEST_HP75_DOS_OUT=134,REQUEST_HP75_LOAD=135;
 private int hp75Drive;
 private File hp75Folder(String sub){File f=sub==null?new File(getFilesDir(),"hp75"):new File(new File(getFilesDir(),"hp75"),sub);f.mkdirs();return f;}
 private File hp75DefaultDisc(){return new File(hp75Folder(null),"HDRIVE1.DAT");}
 private String hp75Disc(int i){return getPreferences(0).getString("hp75/disc"+(i+1),i==0?hp75DefaultDisc().getPath():"");}
 private int hp75Devices(){return getPreferences(0).getInt("hp75/devices",HP75_DISC|HP75_PRINTER);}
 private int hp75ReadOnly(){return getPreferences(0).getInt("hp75/readonly",0);}
 private String hp75DosIn(){return getPreferences(0).getString("hp75/dosin","");}
 private void hp75HpilApply(){hp75HpilApply(-1,false);}
 /** The devices as chosen, with no image in drive empty (-1: none is emptied). */
 private void hp75HpilApply(int empty,boolean detachInput){
  File doslink=hp75Folder("doslink");
  String in=detachInput||hp75DosIn().isEmpty()?"":new File(doslink,"EMU_IN.DAT").getPath();
  hp75HpilSet(handle,hp75Devices(),hp75ReadOnly(),empty==0?"":hp75Disc(0),empty==1?"":hp75Disc(1),in,new File(doslink,"EMU_OUT.DAT").getPath());
 }
 private void hp75HpilChange(android.content.SharedPreferences.Editor edit,String done){
  edit.apply();
  hp75HpilApply();
  if(done!=null)message(done);
 }
 private String hp75DriveAbout(int i){
  String disc=hp75Disc(i);
  int bit=i==0?HP75_DISC:HP75_DISC2;
  if((hp75Devices()&bit)==0)return "off the loop";
  if(disc.isEmpty())return "no image";
  if(hp75DiscStamp(handle,i)==0)return "drive busy";
  String about=hp75CheckImage(disc);
  return new File(disc).getName()+": "+(about.startsWith("!")?about.substring(1):about)+((hp75ReadOnly()&(1<<i))!=0?", read only":"");
 }
 private void watchHp75Drives(AlertDialog dialog,String[] rows,int drive){
  android.os.Handler timer=new android.os.Handler(getMainLooper());
  long[] seen={hp75DiscStamp(handle,0),hp75DiscStamp(handle,1)};
  timer.postDelayed(new Runnable(){
   public void run(){
    if(deviceDialog!=dialog||!showing(dialog)||!dialogs.current(dialog))return;
    for(int i=0;i<2;i++){
     if(drive>=0&&drive!=i)continue;
     long stamp=hp75DiscStamp(handle,i);
     if(stamp==0||stamp==seen[i])continue;
     seen[i]=stamp;
     String name="HDRIVE"+(i+1);
     if(rows==null)dialog.setTitle(name+": "+hp75DriveAbout(i));
     else{
      rows[i]=name+", a drive: "+hp75DriveAbout(i);
      dialog.getListView().invalidateViews();
     }
    }
    timer.postDelayed(this,250);
   }
  },250);
 }
 private void hp75HpilDialog(){
  if(handle==0||hp75Pod(handle)==-1)return;
  int devices=hp75Devices();
  String[] rows={"HDRIVE1, a drive: "+hp75DriveAbout(0),
   "HDRIVE2, a drive: "+hp75DriveAbout(1),
   "LPRTER1, the printer: "+((devices&HP75_PRINTER)!=0?"on the loop, on the printer paper":"off the loop"),
   "DOSLINK, files: "+((devices&HP75_DOSLINK)==0?"off":"on, input "+(hp75DosIn().isEmpty()?"none":hp75DosIn()))};
  deviceTool=this::hp75HpilDialog;
  deviceDialog=dialogs.builder().setTitle("HP-75 HP-IL devices")
   .setItems(rows,(d,which)->{
    if(which==0||which==1)hp75DriveDialog(which);
    else if(which==2)hp75HpilChange(getPreferences(0).edit().putInt("hp75/devices",hp75Devices()^HP75_PRINTER),
      (hp75Devices()&HP75_PRINTER)!=0?"The printer is off the loop.":"The printer is on the loop: it prints on the printer paper.");
    else hp75DoslinkDialog();
   })
   .setNegativeButton("Close",null).show();
  watchHp75Drives(deviceDialog,rows,-1);
 }
 private void hp75DriveDialog(int i){
  String name="HDRIVE"+(i+1),disc=hp75Disc(i);
  int bit=i==0?HP75_DISC:HP75_DISC2;
  java.util.List<String> items=new java.util.ArrayList<>();
  items.add("Mount image…");items.add("Mount image read only…");items.add("New blank image…");
  // The system picker cannot see copies in our private images folder after Eject.
  String other=hp75Disc(1-i);
  File[] saved=hp75Folder("images").listFiles(f->f.isFile()&&!f.getPath().equals(other)&&!f.getPath().equals(disc));
  if(saved!=null&&saved.length>0){
   items.add("Mount saved image…");
   items.add("Mount saved image read only…");
  }
  if(i==0&&hp75DefaultDisc().isFile()&&!disc.equals(hp75DefaultDisc().getPath()))items.add("Mount default image");
  if(!disc.isEmpty()&&new File(disc).isFile())items.add("Export image…");
  if(!disc.isEmpty())items.add("Eject");
  items.add((hp75Devices()&bit)!=0?"Take off the loop":"Put on the loop");
  String[] labels=items.toArray(new String[0]);
  deviceTool=()->hp75DriveDialog(i);
  deviceDialog=dialogs.builder().setTitle(name+": "+hp75DriveAbout(i))
   .setItems(labels,(d,which)->{
    String item=labels[which];
    hp75Drive=i;
    switch(item){
     case "Mount image…":startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),REQUEST_HP75_MOUNT);break;
     case "Mount image read only…":startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),REQUEST_HP75_MOUNT_RO);break;
     case "New blank image…":hp75NewImageDialog(i);break;
     case "Mount saved image…":case "Mount saved image read only…":
      Arrays.sort(saved);
      String[] names=new String[saved.length];
      for(int n=0;n<saved.length;n++)names[n]=saved[n].getName();
      dialogs.builder().setTitle(name+": "+item).setItems(names,(choice,n)->{
       if(!saved[n].getPath().equals(hp75Disc(1-i)))hp75Mount(i,null,saved[n],item.equals("Mount saved image read only…"));
      }).setNegativeButton("Cancel",null).show();
      break;
     case "Mount default image":hp75Mount(i,null,hp75DefaultDisc(),false);break;
     case "Export image…":startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,new File(disc).getName()),REQUEST_HP75_EXPORT);break;
     case "Eject":hp75HpilChange(getPreferences(0).edit().putString("hp75/disc"+(i+1),""),name+" is empty.");break;
     default:hp75HpilChange(getPreferences(0).edit().putInt("hp75/devices",hp75Devices()^bit),(hp75Devices()&bit)!=0?name+" is off the loop.":name+" is on the loop.");
    }
   })
   .setNegativeButton("Cancel",null).show();
  watchHp75Drives(deviceDialog,null,i);
 }
 /** A file name in hp75/images that the other drive's image does not have. */
 private File hp75ImageFile(int i,String wanted){
  String clean=wanted==null?"":wanted.replaceAll("[^A-Za-z0-9._-]","_");
  if(clean.isEmpty()||clean.startsWith("."))clean="HDRIVE"+(i+1)+".DAT";
  if(clean.length()>60)clean=clean.substring(clean.length()-60);
  File folder=hp75Folder("images"),file=new File(folder,clean);
  String other=hp75Disc(1-i);
  for(int k=2;file.getPath().equals(other);k++){int dot=clean.lastIndexOf('.');file=new File(folder,dot>0?clean.substring(0,dot)+"-"+k+clean.substring(dot):clean+"-"+k);}
  return file;
 }
 private void hp75NewImageDialog(int i){
  String[] media=hp75Media();if(media==null)return;
  String[] labels=new String[media.length];int chosen=0;
  for(int k=0;k<media.length;k++){if(media[k].startsWith("*")){chosen=k;labels[k]=media[k].substring(1);}else labels[k]=media[k];}
  dialogs.builder().setTitle("New blank image for HDRIVE"+(i+1))
   .setSingleChoiceItems(labels,chosen,(d,which)->{
    d.dismiss();
    File folder=hp75Folder("images");File file;int k=1;
    do file=new File(folder,"HDRIVE"+(i+1)+(k>1?"-"+k:"")+".DAT");while((file.exists()||file.getPath().equals(hp75Disc(1-i)))&&++k>0);
    String why=hp75NewImage(file.getPath(),which);
    if(!why.isEmpty()){message(why);return;}
    hp75HpilChange(getPreferences(0).edit().putString("hp75/disc"+(i+1),file.getPath()).putInt("hp75/readonly",hp75ReadOnly()&~(1<<i)),
     "HDRIVE"+(i+1)+" has a new "+labels[which]+" image. Export image… saves it where you choose.");
   })
   .setNegativeButton("Cancel",null).show();
 }
 private void hp75DoslinkDialog(){
  boolean on=(hp75Devices()&HP75_DOSLINK)!=0;
  String[] labels=on?new String[]{"Input file…","No input file","Save output…","Clear pointer","Turn off"}:new String[]{"Turn on"};
  /* the title only: a message would hide the list (PRINTER IS ':DL' writes the output, the I/O ROM's ENTER ':DL' reads the input) */
  deviceTool=this::hp75DoslinkDialog;
  deviceDialog=dialogs.builder().setTitle(on?"DOSLINK: on, input "+(hp75DosIn().isEmpty()?"none":hp75DosIn()):"DOSLINK: off")
   .setItems(labels,(d,which)->{
    switch(labels[which]){
     case "Turn on":hp75HpilChange(getPreferences(0).edit().putInt("hp75/devices",hp75Devices()|HP75_DOSLINK),"DOSLINK is on the loop.");break;
     case "Turn off":hp75HpilChange(getPreferences(0).edit().putInt("hp75/devices",hp75Devices()&~HP75_DOSLINK),"DOSLINK is off the loop.");break;
     case "Input file…":startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),REQUEST_HP75_DOS_IN);break;
     case "No input file":new File(hp75Folder("doslink"),"EMU_IN.DAT").delete();hp75HpilChange(getPreferences(0).edit().putString("hp75/dosin",""),"DOSLINK has no input file.");break;
     case "Save output…":
      if(new File(hp75Folder("doslink"),"EMU_OUT.DAT").length()==0){message("The HP-75 has sent nothing to DOSLINK yet.");break;}
      startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"EMU_OUT.DAT"),REQUEST_HP75_DOS_OUT);break;
     default:hp75DoslinkClear(handle);message("DOSLINK starts its files again.");
    }
   })
   .setNegativeButton("Cancel",null).show();
 }
 private void hp75Copy(InputStream in,OutputStream out,long limit)throws IOException{
  if(in==null||out==null)throw new IOException("Cannot open the file");
  byte[] b=new byte[65536];int n;long total=0;
  while((n=in.read(b))!=-1){total+=n;if(total>limit)throw new IOException("The file is too large.");out.write(b,0,n);}
 }
 /** Calculator > Load HP-75 program…, as Tools > Load Program... on Windows: a LIF
  *  image, a raw HP-75 file or a BASIC listing goes into the HP-75's memory through the loader drive.
  *  A file with more than one HP-75 file, or one the HP-75 cannot take, lists them to choose from;
  *  a name already in the HP-75 asks Replace? first. */
 private void hp75LoadPicked(android.net.Uri uri){
  String name=displayName(uri);
  if(name==null||name.isEmpty())name="PROGRAM";
  name=name.replaceAll("[/\\\\\u0000]","_");
  File folder=new File(getCacheDir(),"hp75-load");folder.mkdirs();
  File[] old=folder.listFiles();if(old!=null)for(File f:old)f.delete();
  File staged=new File(folder,name);
  try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(staged)){hp75Copy(in,out,16L<<20);}
  catch(IOException|SecurityException ex){message("Load program: "+ex.getMessage());return;}
  String read=hp75LoadRead(handle,staged.getPath());
  staged.delete();
  if(read==null||read.startsWith("!")){message(read==null?"The file could not be read.":read.substring(1));return;}
  String[] lines=read.split("\n");
  int n=lines.length-1;
  String[] names=new String[n],labels=new String[n];
  boolean[] loadable=new boolean[n],present=new boolean[n],chosen=new boolean[n];
  boolean list=n>1;
  for(int i=0;i<n;i++){
   String[] f=lines[i+1].split("\t",-1);
   names[i]=f[0];loadable[i]="1".equals(f[4]);present[i]="1".equals(f[5]);chosen[i]=loadable[i];
   list|=!loadable[i];
   StringBuilder label=new StringBuilder(f[0]);
   if(loadable[i]){
    label.append(" — ").append(f[1]).append(", ").append(f[2]).append(" bytes");
    if(!f[3].isEmpty())label.append(", ").append(f[3]);
    if(present[i])label.append(" (in the HP-75 already)");
   }else label.append(" — not loadable").append(f[6].isEmpty()?"":": "+f[6]);
   labels[i]=label.toString();
  }
  if(n==0){message("The file holds no HP-75 file.");return;}
  if(!list){hp75LoadReplace(names,chosen,present,0);return;}
  AlertDialog dialog=dialogs.builder().setTitle(name+": "+lines[0])
   .setMultiChoiceItems(labels,chosen,(d,which,on)->{
    if(on&&!loadable[which]){((AlertDialog)d).getListView().setItemChecked(which,false);chosen[which]=false;
     Toast.makeText(this,"Only the HP-75's files can be loaded.",Toast.LENGTH_SHORT).show();}
   })
   .setPositiveButton("Load",(d,w)->hp75LoadReplace(names,chosen,present,0))
   .setNegativeButton("Cancel",null).show();
 }
 /** Replace? for each chosen name the HP-75 holds already (Keep it, or Back, leaves it), then the load. */
 private void hp75LoadReplace(String[] names,boolean[] chosen,boolean[] present,int from){
  for(int i=from;i<names.length;i++)if(chosen[i]&&present[i]){
   final int k=i;
   dialogs.builder().setTitle("Load HP-75 program").setMessage(names[k]+" is already in the HP-75's memory. Replace it?")
    .setPositiveButton("Replace",(d,w)->hp75LoadReplace(names,chosen,present,k+1))
    .setNegativeButton("Keep it",(d,w)->{chosen[k]=false;hp75LoadReplace(names,chosen,present,k+1);})
    .setOnCancelListener(d->{if(dialogs.current(d)){chosen[k]=false;hp75LoadReplace(names,chosen,present,k+1);}}).show();
   return;
  }
  StringBuilder pick=new StringBuilder();int count=0;
  for(boolean c:chosen){pick.append(c?'1':'0');if(c)count++;}
  if(count==0)return;
  String result=hp75Load(handle,pick.toString());
  if(view!=null)view.invalidate();
  boolean ok=result!=null&&!result.startsWith("!");
  TextView body=new TextView(this);body.setTextIsSelectable(true);body.setPadding(dp(20),dp(12),dp(20),dp(8));
  body.setText(result==null?"":ok?result:result.substring(1));
  ScrollView scroll=new ScrollView(this);scroll.addView(body);
  dialogs.builder().setTitle(ok?"Program loaded":"Program not loaded").setView(scroll).setPositiveButton("OK",null).show();
 }
 private void hp75HpilPicked(int request,android.net.Uri uri){
  try{
   if(request==REQUEST_HP75_EXPORT||request==REQUEST_HP75_DOS_OUT){
    File from=request==REQUEST_HP75_EXPORT?new File(hp75Disc(hp75Drive)):new File(hp75Folder("doslink"),"EMU_OUT.DAT");
    try(InputStream in=new FileInputStream(from);OutputStream out=getContentResolver().openOutputStream(uri,"wt")){hp75Copy(in,out,Long.MAX_VALUE);}
    message(request==REQUEST_HP75_EXPORT?"The image is saved.":"DOSLINK's output is saved.");
    return;
   }
   if(request==REQUEST_HP75_DOS_IN){
    String name=displayName(uri);
    File folder=hp75Folder("doslink"),staged=File.createTempFile("input-",".tmp",folder);
    try{
     try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(staged)){
      hp75Copy(in,out,64L<<20);
     }
     if(!staged.renameTo(new File(folder,"EMU_IN.DAT")))throw new IOException("Cannot keep the input file.");
    }finally{staged.delete();}
    // The private path stays the same. Rewind just the input, keeping the output open.
    if(!hp75DosIn().isEmpty())hp75HpilApply(-1,true);
    hp75HpilChange(getPreferences(0).edit().putString("hp75/dosin",name==null?"a file":name),"DOSLINK reads "+(name==null?"the file":name)+".");
    return;
   }
   int i=hp75Drive;boolean readOnly=request==REQUEST_HP75_MOUNT_RO;
   File staged=new File(getCacheDir(),"hp75-mount.dat");
   try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(staged)){hp75Copy(in,out,40L<<20);}
   String about=hp75CheckImage(staged.getPath());
   if(about.startsWith("!")){staged.delete();message(about.substring(1));return;}
   File image=hp75ImageFile(i,displayName(uri));
   if(!image.exists()){hp75Mount(i,staged,image,readOnly);return;}
   if(sameBytes(staged,image)){staged.delete();hp75Mount(i,null,image,readOnly);return;}
   /* What the HP-75 wrote to this app's copy is nowhere else until Export image…. */
   dialogs.builder().setTitle("HDRIVE"+(i+1))
    .setMessage(image.getName()+" is already in this app, and the HP-75 may have written to it. Replace it with the file you chose?")
    .setPositiveButton("Replace",(d,w)->hp75Mount(i,staged,image,readOnly))
    .setNegativeButton("Keep it",(d,w)->{staged.delete();hp75Mount(i,null,image,readOnly);})
    .setNeutralButton("Cancel",(d,w)->staged.delete()).setOnCancelListener(d->staged.delete()).show();
  }catch(IOException|SecurityException ex){message("HP-75 HP-IL: "+ex.getMessage());}
 }
 private static boolean sameBytes(File one,File other)throws IOException{
  if(one.length()!=other.length())return false;
  try(InputStream a=new BufferedInputStream(new FileInputStream(one));InputStream b=new BufferedInputStream(new FileInputStream(other))){
   for(int c;(c=a.read())!=-1;)if(c!=b.read())return false;
  }
  return true;
 }
 /** The image into drive i: staged takes its place first, or null for the one that is there. */
 private void hp75Mount(int i,File staged,File image,boolean readOnly){
  try{
   if(staged!=null){
    hp75HpilApply(i,false);   /* out of the drive first: the same name again is a new medium only then */
    if(!staged.renameTo(image)){hp75HpilApply();throw new IOException("Cannot keep "+image.getName());}
   }
   String about=hp75CheckImage(image.getPath());
   if(about.startsWith("!")){hp75HpilApply();message(about.substring(1));return;}
   int ro=readOnly?hp75ReadOnly()|(1<<i):hp75ReadOnly()&~(1<<i);
   hp75HpilChange(getPreferences(0).edit().putString("hp75/disc"+(i+1),image.getPath()).putInt("hp75/readonly",ro),
    image.getName()+" ("+about+") is in HDRIVE"+(i+1)+(readOnly?", read only.":". Export image… saves it back where you choose."));
  }catch(IOException|SecurityException ex){message("HP-75 HP-IL: "+ex.getMessage());}
 }
/** the Q2: the model's firmware (15C original, CE, Max; 16C, Extended).
 *  Switching asks first, then cold-starts; the saved state names its firmware,
 *  so a restart resumes on the one chosen. */
private void chooseFirmware(){
  int count=firmwareCount(handle);if(count<2)return;
  String[] names=new String[count],labels=new String[count];String current=firmwareCurrent(handle);int selected=0;
  for(int i=0;i<count;i++){names[i]=firmwareName(handle,i);labels[i]=firmwareLabel(handle,i);if(names[i].equals(current))selected=i;}
  dialogs.builder().setTitle("Firmware for "+calculatorName(model)).setSingleChoiceItems(labels,selected,(d,which)->{
   d.dismiss();
   if(names[which].equals(current))return;
   dialogs.builder().setTitle("Switch to "+labels[which]+"?")
    .setMessage("This clears the calculator's memory (as a battery change) and starts it afresh.")
    .setPositiveButton("Switch",(d2,w)->beforeClearing("switching firmware",()->{
     if(!firmwareSelect(handle,names[which])){message("The firmware could not be loaded. Nothing changed.");return;}
     previousToolModel=toolModel();
     applyBeepPreference();
     paused=!running(handle);
     followCalculator();
     saveFor(model);message("Firmware: "+labels[which]+".");
    })).setNegativeButton("Cancel",null).show();
  }).setNegativeButton("Cancel",null).show();
 }
 /** Pick the model's appearance; the face switches without touching
  *  the machine (select's same-model path) and the choice is remembered. */
 /** View > Overlay. Default, the open calculator's overlays with their submenus (a dialog each),
  *  then Browse... for an overlay file (doc/native/overlay-format.md). */
 /** View > Virtual keyboard: shows the device's keyboard for the HP-75C, or hides it when it is up. */
 private void toggleVirtualKeyboard(){
  if(view==null||handle==0||(capabilities(handle)&CAP_HP75)==0)return;
  view.requestFocus();
  android.view.inputmethod.InputMethodManager ime=getSystemService(android.view.inputmethod.InputMethodManager.class);
  WindowInsets insets=view.getRootWindowInsets();
  /* Before Android 11 the insets cannot tell; there, hiding answers whether it was up. */
  boolean shown=Build.VERSION.SDK_INT>=30?insets!=null&&insets.isVisible(WindowInsets.Type.ime())
   :ime!=null&&ime.hideSoftInputFromWindow(view.getWindowToken(),0);
  if(ime==null)return;
  if(shown)ime.hideSoftInputFromWindow(view.getWindowToken(),0);
  else{ime.restartInput(view);ime.showSoftInput(view,0);}
 }
 private void hideVirtualKeyboard(){
  android.view.inputmethod.InputMethodManager ime=getSystemService(android.view.inputmethod.InputMethodManager.class);
  if(view!=null&&ime!=null)ime.hideSoftInputFromWindow(view.getWindowToken(),0);
 }
 private void showOverlay(int index){
  String error=overlayChoose(handle,index);
  if(error!=null)message("Overlay: "+error);
  if(view!=null)view.invalidate();
 }
 private void chooseOverlay(){
  final ArrayList<String> labels=new ArrayList<>();final ArrayList<Integer> actions=new ArrayList<>();   // action: -1 Default, i the built-in i, -2 Browse, -100-g group g
  final int choice=overlayChoice(handle),count=overlayCount();int selected=-1;
  boolean grouped=overlayMenuGrouped(handle);
  labels.add("Default");actions.add(-1);if(choice==-1)selected=0;
  for(int i=0;i<count;i++)if((!grouped||overlayGroup(i).isEmpty())&&overlayFits(handle,i)){if(choice==i)selected=labels.size();labels.add(overlayName(i));actions.add(i);}
  for(int g=0;grouped&&g<overlayGroupCount();g++){
   if(!overlayGroupFits(handle,g))continue;
   String group=overlayGroupName(g);boolean any=false,has=false;
   for(int i=0;i<count;i++)if(overlayGroup(i).equals(group)&&overlayFits(handle,i)){any=true;has|=choice==i;}
   if(!any)continue;
   if(has)selected=labels.size();labels.add(group+" \u25B8");actions.add(-100-g);
  }
  // The plugged-in modules' overlays, at the top level, in a section of their own before Browse (-3: a divider)
  int[] modules=overlayModuleEntries(handle);
  if(modules!=null&&modules.length>0){
   labels.add("");actions.add(-3);
   for(int i:modules){if(choice==i)selected=labels.size();labels.add(overlayName(i));actions.add(i);}
  }
  labels.add("");actions.add(-3);
  labels.add("Browse\u2026");actions.add(-2);
  dialogs.builder().setTitle("Keyboard overlay").setSingleChoiceItems(dividedChoices(labels,actions),selected,(d,which)->{
   if(actions.get(which)==-3)return;
   d.dismiss();int action=actions.get(which);
   if(action==-2)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),115);
   else if(action<=-100)chooseOverlayGroup(overlayGroupName(-100-action));
   else showOverlay(action);
  }).setNegativeButton("Cancel",null).show();
 }
 /** A single-choice list whose action -3 rows are dividers: a line, not a choice. */
 private android.widget.ListAdapter dividedChoices(final List<String> labels,final List<Integer> actions){
  return new android.widget.ArrayAdapter<String>(this,android.R.layout.select_dialog_singlechoice,labels){
   @Override public boolean areAllItemsEnabled(){return false;}
   @Override public boolean isEnabled(int i){return actions.get(i)!=-3;}
   @Override public int getViewTypeCount(){return 2;}
   @Override public int getItemViewType(int i){return actions.get(i)==-3?1:0;}
   @Override public View getView(int i,View convert,android.view.ViewGroup parent){
    if(actions.get(i)!=-3)return super.getView(i,convert,parent);
    if(convert!=null)return convert;
    android.widget.FrameLayout row=new android.widget.FrameLayout(getContext());
    int pad=Math.round(8*getResources().getDisplayMetrics().density);
    View line=new View(getContext());line.setBackgroundColor(0x33808080);
    row.addView(line,new android.widget.FrameLayout.LayoutParams(android.view.ViewGroup.LayoutParams.MATCH_PARENT,Math.max(1,Math.round(getResources().getDisplayMetrics().density))));
    row.setPadding(pad,pad/2,pad,pad/2);return row;
   }
  };
 }
 private void chooseOverlayGroup(final String group){
  final ArrayList<String> labels=new ArrayList<>();final ArrayList<Integer> indexes=new ArrayList<>();int selected=-1;final int choice=overlayChoice(handle);
  for(int i=0;i<overlayCount();i++)if(overlayGroup(i).equals(group)&&overlayFits(handle,i)){if(choice==i)selected=labels.size();labels.add(overlayName(i));indexes.add(i);}
  dialogs.builder().setTitle(group).setSingleChoiceItems(labels.toArray(new String[0]),selected,(d,which)->{d.dismiss();showOverlay(indexes.get(which));})
   .setNegativeButton("Cancel",null).show();
 }
 private void chooseVariant(){
  final List<String> pac=faceplatePacs.variants(model,skin);
  if(!pac.isEmpty()){choosePacVariant(pac);return;}
  final String[] variants=variantLabels(model);
  if(variants.length==0){message("This model has one appearance.");return;}
  final String stored=getPreferences(0).getString(VARIANT_PREF+model,"");
  ArrayList<String> items=new ArrayList<>();items.add(hasAdaptive(model)?variantName(model,"adaptive"):"Standard");
  int selected=0;
  for(int i=0;i<variants.length;i++){if(variants[i].equals(stored))selected=i+1;items.add(variantName(model,variants[i]));}
  dialogs.builder().setTitle("Variant for "+calculatorName(model))
   .setSingleChoiceItems(items.toArray(new String[0]),selected,(d,which)->{
    d.dismiss();
    String label=which==0?"":variants[which-1];
    if(label.equals(stored))return;
    if(label.isEmpty())getPreferences(0).edit().remove(VARIANT_PREF+model).commit();
    else getPreferences(0).edit().putString(VARIANT_PREF+model,label).commit();
    if(!select(model)){   // a failed switch keeps the previous choice
     if(stored.isEmpty())getPreferences(0).edit().remove(VARIANT_PREF+model).commit();
     else getPreferences(0).edit().putString(VARIANT_PREF+model,stored).commit();
    }
   }).setNegativeButton("Cancel",null).show();
 }
/** A pac face's variants (a pac manifest's <variant> entries, as on Win32): its base KML's label, else
 *  "Default", then each variant's KML label. The choice is the model's skin. */
 private void choosePacVariant(List<String> pac){
  final ArrayList<String> ids=new ArrayList<>();ids.add(faceplatePacs.base(model,skin));ids.addAll(pac);
  ArrayList<String> items=new ArrayList<>();
  int selected=0;
  for(int i=0;i<ids.size();i++){
   if(ids.get(i).equals(skin))selected=i;
   String label=kmlLabel(resolveKml(model,ids.get(i)));
   items.add(label!=null?label:i==0?"Default":variantName(model,ids.get(i)));
  }
  dialogs.builder().setTitle("Variant for "+calculatorName(model))
   .setSingleChoiceItems(items.toArray(new String[0]),selected,(d,which)->{
    d.dismiss();
    if(ids.get(which).equals(skin))return;
    String prior=getPreferences(0).getString("skin/"+model,"auto");
    getPreferences(0).edit().putString("skin/"+model,ids.get(which)).commit();
    if(!select(model))getPreferences(0).edit().putString("skin/"+model,prior).commit();
   }).setNegativeButton("Cancel",null).show();
 }
 private static String kmlLabel(File kml){
  try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(kml),"UTF-8"))){
   String line;while((line=in.readLine())!=null){
    line=line.trim();
    if(line.startsWith("label")){String v=line.replaceFirst("^label\\s+","").replaceAll("^\"|\"$","");if(!v.isEmpty())return v;}
   }
  }catch(IOException ignored){}
  return null;
 }
/** Help > About says the version number. versionName is
 * generated from the one VERSION file (app/build.gradle), the same source as
 * the Windows About (native/about.h) and the page's version.js. */
/** Help > HP documentation as a list; Applications and Users' Library
 *  Solutions open lists of their own (Help is already a submenu). A link opens in the browser. */
private void docsDialog(int menu,String title){
 if(handle==0)return;
 final java.util.ArrayList<String> labels=new java.util.ArrayList<>(),urls=new java.util.ArrayList<>();
 final java.util.ArrayList<Integer> subs=new java.util.ArrayList<>();
 for(String line:docs(handle).split("\n")){
  String[] f=line.split("\t",-1);
  if(f.length<5||Integer.parseInt(f[0])!=menu)continue;
  int sub=Integer.parseInt(f[1]);
  labels.add(sub>0?f[3]+" \u203A":f[3]);urls.add(f[4]);subs.add(sub);
 }
 if(labels.isEmpty()){message("No HP documentation is listed for this calculator.");return;}
 dialogs.builder().setTitle(title)
  .setItems(labels.toArray(new String[0]),(d,i)->{
   if(subs.get(i)>0){docsDialog(subs.get(i),labels.get(i).replace(" \u203A",""));return;}
   try{startActivity(new Intent(Intent.ACTION_VIEW,android.net.Uri.parse(urls.get(i))));}
   catch(android.content.ActivityNotFoundException ex){message("No app here opens web links: "+urls.get(i));}
  })
  .setNegativeButton("Close",null).show();
}
private void aboutDialog(){
 String version="";
 try{String name=getPackageManager().getPackageInfo(getPackageName(),0).versionName;version=name==null?"":name;}catch(Exception ignored){}
 dialogs.builder().setTitle("About Nonpareil+")
  .setMessage("Nonpareil+ "+version+"\nUpstream emulator: Eric Smith and contributors\n"+
   "HP-75C: Emu75 by J-F Garnier\n"+
   "HP-41: parts adapted from V41 by Warren Furlow, Christoph Gießelink and contributors\n"+
   "Wand constants from NIST (CODATA 2022, SP 811, DLMF). "+
   "Standard Atomic Weights 2024 and Abridged Standard Atomic Weights 2024 © CIAAW 2024. "+
   "Contains public sector information licensed under the Open Government Licence v3.0.\n"+
   "Android frontend: Eric Rechlin\n"+
   "Code from Nonpareil: GPL version 3. New code of Nonpareil+: GPL version 2 or later.")
  .setNeutralButton("Licenses and credits",(d,i)->licenseList())
  .setPositiveButton("OK",null).show();
}

private String licenseAsset(String path) throws IOException {
 try (InputStream input=getAssets().open(path);
      ByteArrayOutputStream text=new ByteArrayOutputStream()) {
  byte[] buffer=new byte[4096];
  for (int count; (count=input.read(buffer))!=-1;) text.write(buffer,0,count);
  return new String(text.toByteArray(),StandardCharsets.UTF_8);
 }
}

private void licenseList(){
 try {
  ArrayList<String> titles=new ArrayList<>(), paths=new ArrayList<>();
  for(String row:licenseAsset("LICENSES/catalog.tsv").split("\n")){
   String[] entry=row.split("\t",2);
   titles.add(entry[0]);
   paths.add(entry[1]);
  }
  dialogs.builder().setTitle("Licenses and credits")
   .setItems(titles.toArray(new String[0]),(d,i)->showLicense(titles.get(i),paths.get(i)))
   .setNegativeButton("Back",(d,i)->aboutDialog()).show();
 } catch(IOException e){ message("The bundled license list could not be opened."); }
}

private void showLicense(String title,String path){
 try {
  dialogs.builder().setTitle(title).setMessage(licenseAsset(path))
   .setPositiveButton("Back",(d,i)->licenseList()).show();
 } catch(IOException e){ message("The bundled license text could not be opened."); }
}
private boolean defaultSkinSelected(){
  return "adaptive".equals(skin) || ("natural".equals(skin) && !hasAdaptive(model)) ||
    Arrays.asList(variantLabels(model)).contains(skin);
 }
 private String describeSkin(String name,String label,boolean paired,int variants){
  int traits=traitsOf(model,label);
  String rotation=paired || (traits&8)!=0?"follows rotation":(traits&3)==1?"horizontal":"vertical";
  return name+" ("+((traits&4)!=0?"adaptive":"bitmap")+", "+rotation+
    (variants>1?", "+variants+" variants":"")+")";
 }
 private void chooseSkin(){
  try{showSkinChoices();}catch(IllegalArgumentException ex){message(ex.getMessage());}
 }
 private void showSkinChoices(){
  ArrayList<String> ids=new ArrayList<>(),items=new ArrayList<>();
  List<String> variants=Arrays.asList(variantLabels(model));
  boolean adaptive=hasAdaptive(model);
  String base=adaptive?"adaptive":"natural";
  String[] basePair=adaptive?null:familyPair(model,base);
  ids.add("auto");items.add(describeSkin("Default",base,basePair!=null&&basePair[1]!=null&&basePair[2]!=null,variants.size()+1));
  Set<String> families=new HashSet<>();
  int selected=0;
  String shown=faceplatePacs.base(model,skin);
  if(shown==null)shown=skin;
  for(String label:skinLabels(model)){
   if(label.equals(base)||variants.contains(label)||faceplatePacs.isVariant(model,label))continue;
   String family=CalculatorBundle.skinFamily(label);
   if(family.isEmpty()||!families.add(family))continue;
   String[] pair=familyPair(model,label);
   int pacVariants=faceplatePacs.variants(model,label).size();
   ids.add(label);items.add(describeSkin(faceplatePacs.get(model,label)!=null?skinTitle(model,label):variantName(model,label),label,pair[1]!=null&&pair[2]!=null,pacVariants>0?pacVariants+1:0));
   if(CalculatorBundle.skinFamily(shown).equals(family))selected=items.size()-1;
  }
  if(adaptive && hasStock(model)){
   String[] stockPair=familyPair(model,"natural");
   ids.add("stock");items.add(describeSkin("Stock","natural",stockPair[1]!=null&&stockPair[2]!=null,0));
   if(CalculatorBundle.skinFamily(skin).isEmpty())selected=items.size()-1;
  }
  dialogs.builder().setTitle("Skin for "+calculatorName(model)).setSingleChoiceItems(items.toArray(new String[0]),selected,(d,which)->{
   d.dismiss();
   String prior=getPreferences(0).getString("skin/"+model,"auto");
   getPreferences(0).edit().putString("skin/"+model,ids.get(which)).apply();
   if(!select(model))getPreferences(0).edit().putString("skin/"+model,prior).apply();
  }).setNegativeButton("Cancel",null).show();
 }
private void installBundle(android.net.Uri uri){
  File archive=new File(getCacheDir(),"install-bundle.zip");
  File temp=null;
  long trial=0;
  try{
   CalculatorBundle.copy(getContentResolver().openInputStream(uri),archive);
   if(!CalculatorBundle.isZip(archive))throw new IOException("Selected file is not a ZIP bundle");
   Set<String> known=new HashSet<>(Arrays.asList(scanModels()));
   temp=CalculatorBundle.newTempDirectory(getFilesDir());
   CalculatorBundle.Plan plan=CalculatorBundle.extract(archive,temp,known);
   if(!plan.calculator){
    /* A skin-only bundle (KML and images, no NCD) runs on the app's own
       ROM through np_open_rom; nothing of the model's NCD is copied into it. */
    if(romFor(plan.model)==null)throw new IOException("Model ROM not found for skin install");
   }
   /* Shared native preflight parses the KML exactly as the loader will:
      flat image names, bounded aggregate decoded memory, and the parsed
      model must agree with the installation plan. Runs before any trial
      open, so NCD or pixel decodes never see a rejected bundle. */
   StringBuilder preflightModel=new StringBuilder(),preflightError=new StringBuilder();
   if(!skinPreflight(plan.kml.getPath(),preflightModel,preflightError))
    throw new IOException(preflightError.length()>0?preflightError.toString():"Bundle rejected by skin preflight");
   if(!preflightModel.toString().equals(plan.model))
    throw new IOException("Parsed calculator model does not match the bundle");
   if(!plan.calculator){
    int direction=skinTraits(plan.kml.getPath())&3;
    if(direction<1||direction>2)throw new IOException("Cannot determine skin orientation");
    String[] pair=familyPair(plan.model,plan.skin);
    if(pair[direction]!=null)throw new IOException("This skin family already has a "+(direction==1?"horizontal":"vertical")+" layout");
   }
   trial=plan.calculator?open(plan.kml.getPath()):openSkin(plan.model,plan.kml);
   if(trial==0)throw new IOException("Rejected by the calculator loader:\n"+openError());
   close(trial);trial=0;
   File parent=plan.calculator?new File(getFilesDir(),"calculators"):new File(getFilesDir(),"skins");
   if(!parent.isDirectory()&&!parent.mkdirs())throw new IOException("Cannot create "+parent);
   File destination=plan.calculator?new File(parent,plan.model):new File(parent,plan.model+"-"+plan.skin);
   if(destination.isDirectory())throw new IOException("Already installed: "+destination.getName());
   if(!temp.renameTo(destination))throw new IOException("Cannot store installation");
   temp=null; /* retained */
   if(plan.calculator){models=scanModels();message("Calculator "+catalogLabel(plan.model)+" installed. Select it from Choose calculator…");}
   else message("Skin "+plan.skin+" for "+calculatorName(plan.model)+" installed. Select it from Select skin.");
  }catch(IOException|IllegalArgumentException ex){message(ex.toString());}
  finally{
   if(trial!=0)close(trial);
   if(temp!=null)CalculatorBundle.deleteDirectory(temp);
  }
 }
 private void exportPaper(){
  int[] dots=paper(handle);
  if(dots.length==0){message("No printer output yet.");return;}
  if(bluePrintColor())colorPaperDots(dots,Color.BLACK);
  // Snapshot the whole roll before opening the picker.
  File snapshot=new File(getCacheDir(),PAPER_EXPORT);
  Bitmap roll=Bitmap.createBitmap(dots,PaperCells.WIDTH,dots.length/PaperCells.WIDTH,Bitmap.Config.ARGB_8888);
  try{
   try(OutputStream out=new FileOutputStream(snapshot)){
    if(!roll.compress(Bitmap.CompressFormat.PNG,100,out))throw new IOException("Cannot encode printer paper");
   }
   super.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("image/png")
    .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,PAPER_EXPORT),REQUEST_SAVE_PAPER);
  }catch(IOException|ActivityNotFoundException ex){
   snapshot.delete();
   message("Cannot export printer paper: "+ex.getMessage());
  }finally{roll.recycle();}
 }
 /** Printer paper as plain text (np_paper_text, doc/native/printer-text.md): on the
  *  clipboard, or a UTF-8 file through the system's document picker. What the last
  *  copy put on the clipboard is kept for the tests. */
 String lastPaperText;
 void copyPaperText(){
  String text=paperPlainText(handle);
  if(text==null){message("No printer output yet.");return;}
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
  if(clipboard==null){message("Clipboard unavailable.");return;}
  clipboard.setPrimaryClip(android.content.ClipData.newPlainText("Printer paper",text));
  lastPaperText=text;
  // Android 13+ shows its own copy confirmation.
  if(Build.VERSION.SDK_INT<33)android.widget.Toast.makeText(this,"Printer paper copied as text.",android.widget.Toast.LENGTH_SHORT).show();
 }
 void savePaperText(){
  String text=paperPlainText(handle);
  if(text==null){message("No printer output yet.");return;}
  File snapshot=new File(getCacheDir(),PAPER_TEXT_EXPORT);
  try{
   try(OutputStream out=new FileOutputStream(snapshot)){out.write(text.getBytes(StandardCharsets.UTF_8));}
   super.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain")
    .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,model+"-paper.txt"),REQUEST_SAVE_PAPER_TEXT);
  }catch(IOException|ActivityNotFoundException ex){
   snapshot.delete();
   message("Cannot save printer paper as text: "+ex.getMessage());
  }
 }
 private void finishPaperExport(int result,Intent data,String name){
  File snapshot=new File(getCacheDir(),name);
  try{
   if(result==RESULT_OK&&data!=null&&data.getData()!=null){
    try(InputStream in=new FileInputStream(snapshot);OutputStream out=getContentResolver().openOutputStream(data.getData(),"wt")){
     if(out==null)throw new IOException("Cannot open destination");
     byte[] buffer=new byte[8192];int n;while((n=in.read(buffer))!=-1)out.write(buffer,0,n);
    }
   }
  }catch(IOException|SecurityException ex){message("Cannot export printer paper: "+ex.getMessage());}
  finally{snapshot.delete();}
 }
 /** A file chosen after the system closed the app behind the picker comes back before the
  *  calculator is open, when the calculators are prepared on their own thread (a first start, or
  *  with faceplate pacs installed). It waits here for finishStartup. */
 private Runnable resultWaiting;
 private void deliverWaitingResult(){
  if(resultWaiting!=null){Runnable waiting=resultWaiting;resultWaiting=null;waiting.run();}
 }
 // Returning from a picker after a shortcut must not edit the replacement.
 private final Set<Integer> pendingPickers=new HashSet<>(),expiredPickers=new HashSet<>();
 /** Every file picker is opened here: a device can be without one. */
 @Override public void startActivityForResult(Intent intent,int request){
  try{
   super.startActivityForResult(intent,request);
   if(request>=0){expiredPickers.remove(request);pendingPickers.add(request);}
  }
  catch(ActivityNotFoundException ex){
   if(request<0)throw ex;   /* startActivity: a web link has its own message */
   message("No app here opens or saves files.");
  }
 }
 private InputStream pickedInput(Intent data)throws IOException{
  InputStream in=getContentResolver().openInputStream(data.getData());
  if(in==null)throw new IOException("Cannot open the selected file.");
  return in;
 }
 @Override protected void onActivityResult(int request,int result,Intent data){
  // A single BASIC listing can start typing into the ROM without another dialog.
  if(handle==0||request==REQUEST_HP75_LOAD&&!resumed){
   resultWaiting=()->onActivityResult(request,result,data);return;
  }
  finishPaste(false);
  super.onActivityResult(request,result,data);
  pendingPickers.remove(request);
  if(expiredPickers.remove(request))return;
  if(request==ProgramMemory.OPEN_TEXT || request==ProgramMemory.SAVE_TEXT || request==ProgramMemory.SAVE_RAW){
   programMemory.finishDocument(request,result,data);return;
  }
  if(request==REQUEST_SAVE_PAPER){finishPaperExport(result,data,PAPER_EXPORT);return;}
  if(request==REQUEST_SAVE_PAPER_TEXT){finishPaperExport(result,data,PAPER_TEXT_EXPORT);return;}
  if(result!=RESULT_OK||data==null||data.getData()==null)return;
  if(request>=REQUEST_HP75_MOUNT&&request<=REQUEST_HP75_DOS_OUT){hp75HpilPicked(request,data.getData());return;}
  if(request==REQUEST_HP75_LOAD){
   if(hp75Pod(handle)==-1||!running(handle))message("Resume the HP-75 before loading a program.");
   else hp75LoadPicked(data.getData());
   return;
  }
  if(request==110){installBundle(data.getData());return;}
  try {
   if(request==REQUEST_SAVE_STATE||request==REQUEST_OPEN_STATE){statePicked(request,data.getData());return;}
   if(request==100||request==103||request==105||request==107){
    File target=new File(getCacheDir(),"insert-card.xml");
    try(InputStream in=pickedInput(data);OutputStream out=new FileOutputStream(target)){
     byte[] b=new byte[8192];int n,total=0;while((n=in.read(b))!=-1){total+=n;if(total>(request==107?64*1024*1024:65536))throw new IOException("File too large");out.write(b,0,n);}
    }
    if(request==107){importV41(target);}
    else if(request==105){importDump(target);}
    else if(request==103){message(programImport(handle,target.getPath()));}
    else confirmCard(target.getPath(),()->insertCard(target.getPath(),0));
   }else if(request==115){   // Browse... for an overlay file
    ByteArrayOutputStream bytes=new ByteArrayOutputStream();
    try(InputStream in=pickedInput(data)){
     byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1){if(bytes.size()+n>8*1024*1024)throw new IOException("An overlay file is at most 8 MB of text.");bytes.write(b,0,n);}
    }
    String error=overlayChooseText(handle,bytes.toByteArray());
    if(error!=null)message("Overlay: "+error);
    if(view!=null)view.invalidate();
   }else if(request==116){
    File track=new File(getCacheDir(),"hp41-insert-track.xml");
    try(InputStream in=pickedInput(data);OutputStream out=new FileOutputStream(track)){
     byte[] b=new byte[8192];int n,total=0;while((n=in.read(b))!=-1){total+=n;if(total>65536)throw new IOException("Data track file too large");out.write(b,0,n);}
    }
    String trackResult=hp41DataTrack(handle,track.getPath(),false);
    modules.say(trackResult.substring(1));
    if(!trackResult.startsWith("1"))message(trackResult.substring(1));
   }else if(request==117){
    try(InputStream in=new FileInputStream(new File(getCacheDir(),"hp41-data-track.xml"));
        OutputStream out=getContentResolver().openOutputStream(data.getData(),"wt")){
     if(out==null)throw new IOException("Cannot open destination");
     byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1)out.write(b,0,n);
    }
   }else if(request==113){
    // Recheck if a program stopped during file selection or the activity was recreated.
    String warning=confirmedCardTarget==handle?null:cardWarning41(handle);
    confirmedCardTarget=0;
    confirmCard("Read card",warning,"Replace program",()->readPickedCard41(data));
   }else if(request==112){
    int port=modules.pendingPort;
    boolean valid=model.equals(modules.pendingModel)&&port>=1&&port<=4;
    modules.pendingPort=0;modules.pendingModel=null;
    if(!valid){message("The calculator or module port changed. Select the file again.");return;}
    /* A .ROM image (by its name) is converted first (HP41Modules.installRom). */
    String name=displayName(data.getData());
    boolean rom=name!=null&&name.toLowerCase(Locale.ROOT).endsWith(".rom");
    File target=rom?File.createTempFile("picked-",".rom",getCacheDir()):File.createTempFile("module-",".mod",getFilesDir());
    try(InputStream in=pickedInput(data);OutputStream out=new FileOutputStream(target)){
      byte[]b=new byte[8192];int n,total=0;while((n=in.read(b))!=-1){total+=n;if(total>8*1024*1024)throw new IOException("Module too large");out.write(b,0,n);}
    }catch(IOException|SecurityException ex){target.delete();throw ex;}
    if(rom)modules.installRom(port,target.getPath(),name,0);
    else modules.install(port,target.getPath(),true);
   }else if(request==102){
    File target=File.createTempFile("module-",".mod",getFilesDir());
    try(InputStream in=pickedInput(data);OutputStream out=new FileOutputStream(target)){
      byte[]b=new byte[8192];int n,total=0;while((n=in.read(b))!=-1){total+=n;if(total>8*1024*1024)throw new IOException("Module too large");out.write(b,0,n);}
    }catch(IOException|SecurityException ex){target.delete();throw ex;}
    String error=moduleLoadChecked(handle,target.getPath());
    if(error!=null){target.delete();message(error);}
    else modulesChanged();
   }else if(request==101||request==104||request==106||request==108||request==109){
    try(InputStream in=new FileInputStream(new File(getCacheDir(),request==109?"instruction-trace.txt":request==108?"export-v41.zip":request==106?"dump.d41":request==104?"programs.raw":(request==101&&model.equals("65")?"returned-card.prog":"returned-card.xml")));OutputStream out=getContentResolver().openOutputStream(data.getData(),"wt")){
     if(out==null)throw new IOException("Cannot open destination");byte[]b=new byte[8192];int n;while((n=in.read(b))!=-1)out.write(b,0,n);
    }
   }
  }catch(IOException|SecurityException ex){message("Cannot access the selected file. "+ex.getMessage());}
 }
/** Panamatik's voltage and temperature displays show the battery's, from the system's sticky
 *  battery broadcast (no permission). EXTRA_VOLTAGE is in millivolts (a few old devices give
 *  volts), EXTRA_TEMPERATURE in tenths of a degree Celsius; a value missing gives the board's
 *  defaults. */
private android.content.BroadcastReceiver battery;
private static void batteryChanged(Intent intent){
 if(intent==null)return;
 int mv=intent.getIntExtra(android.os.BatteryManager.EXTRA_VOLTAGE,-1);
 int tenths=intent.getIntExtra(android.os.BatteryManager.EXTRA_TEMPERATURE,Integer.MIN_VALUE);
 double volts=mv<=0?Double.NaN:mv<100?mv:mv/1000.0;
 double celsius=tenths==Integer.MIN_VALUE?Double.NaN:tenths/10.0;
 lpHostSensors(volts,celsius);
}
private void batteryWatch(boolean on){
 try {
  if(on&&battery==null){
   battery=new android.content.BroadcastReceiver(){@Override public void onReceive(android.content.Context c,Intent i){batteryChanged(i);}};
   batteryChanged(registerReceiver(battery,new android.content.IntentFilter(Intent.ACTION_BATTERY_CHANGED)));
  }else if(!on&&battery!=null){unregisterReceiver(battery);battery=null;}
 }catch(RuntimeException ex){battery=null;}
}
private void saveStateAs(){
 if(state(handle,new File(getCacheDir(),STATE_EXPORT).getPath(),true))exportState(model+".nst");
 else message("Cannot prepare a state file. Free some space and try again.");
}
private boolean leavingWithoutSave,failedAtPause;
private void saveBeforeLeaving(){
 if(handle==0||save()){super.onBackPressed();return;}
 dialogs.builder().setTitle("Cannot save "+calculatorName(model))
  .setMessage("Your work is still open. Check available storage and try again. A state file does not include printer paper.")
  .setPositiveButton("Try again",(d,w)->saveBeforeLeaving())
  .setNeutralButton("Save as a file",(d,w)->saveStateAs())
  .setNegativeButton("Leave without saving",(d,w)->{leavingWithoutSave=true;super.onBackPressed();}).show();
}
@Override protected void onPause(){
 batteryWatch(false);
 finishPaste(false);
 resumed=false;
 // Capture the true run state (a breakpoint stop must not resurrect on resume).
 if(handle!=0){
  paused=!running(handle);pause(handle,true);
  boolean stored=!leavingWithoutSave&&save();
  stampContinuity(stored);
  failedAtPause=!stored&&!leavingWithoutSave;
  if(!failedAtPause)saveNote(model).delete();
  leavingWithoutSave=false;
 }
 if(view!=null)view.active=false;
 android.view.Choreographer.getInstance().removeFrameCallback(frameCallback);
 super.onPause();
}
@Override protected void onResume(){
 super.onResume();
 batteryWatch(true);
 applySystemBars();
 resumed=true;
 tickLast=System.nanoTime();
 if(handle!=0){prepareSaveNote();applyBeepPreference();pause(handle,paused);view.active=true;view.invalidate();applyContinuity();programMemory.offerDraft();deliverWaitingResult();}
 if(failedAtPause){
  failedAtPause=false;
  message("The last save failed. Your calculator is still open. Check available storage before leaving.");
 }
 android.view.Choreographer.getInstance().postFrameCallback(frameCallback);
}
/** The system Back button leaves a tool page (the
 *  debugger, or the back label) for the calculator, as it leaves any other
 *  screen one level down; it closed the app from there. On the calculator
 *  itself it closes the app as before. */
@Override public void onBackPressed(){
 if(pasteActive){finishPaste(true);return;}
 if(drawer!=null&&drawer.shown()){drawer.close();return;}
 if(page!=0){showPage(0);return;}
 beforeLeaving("closing the calculator",this::saveBeforeLeaving);
}
@Override protected void onDestroy(){closeSessionDialogs();programMemory.close();programLibrary.close();releaseCardArt();if(registerEditor!=null)registerEditor.close();if(cardLibrary!=null)cardLibrary.close();if(handle!=0){close(handle);handle=0;}super.onDestroy();}
private final Configuration screenConfig=new Configuration();
/** Rotation without recreating the Activity (manifest configChanges): the
 *  native core, its handle, open dialogs, register drafts, paper and
 *  debugger state are untouched. A stock pair (natural and portrait, or a
 *  custom family) shows the face for the new orientation through select()'s
 *  same-model path, the one a live skin change takes; any other face only
 *  lays out again (an adaptive face re-renders at the new size). Recreation
 *  (onSaveInstanceState/onRestoreInstanceState) still covers process death
 *  and the configuration changes not handled here. */
@Override public void onConfigurationChanged(Configuration config){
 super.onConfigurationChanged(config);
 configurationChanges++;
 // Android updates Resources before this callback. A keyboard change by
 // itself leaves the face and any Paste in progress alone.
 if((screenConfig.updateFrom(config)&(ActivityInfo.CONFIG_SCREEN_SIZE|ActivityInfo.CONFIG_ORIENTATION))==0)return;
 finishPaste(false);
 if(handle==0||view==null)return; // still preparing: the progress view lays itself out
 if(manualFaceOrientation!=0&&config.orientation!=manualScreenOrientation)applyOrientationLock();
 String wanted;
 try{wanted=resolveSkin(model);}catch(IllegalArgumentException ex){wanted=skin;}
 if(!wanted.equals(skin)&&select(model))return;
 if(drawer!=null)drawer.resize();
 /* The pane follows the new layout — its width is re-taken, and
    a window that lost the room closes it until it has it again. */
 if(sidePane!=null){sidePane.resize();applySidePane();}
 view.requestLayout();view.invalidate();
}
/** Configuration changes handled in place, for tests. */
int configurationChanges;
@Override protected void onSaveInstanceState(Bundle state){super.onSaveInstanceState(state);state.putString("active-model",model);state.putString("pending-module-model",modules.pendingModel);state.putInt("pending-module-port",modules.pendingPort);state.putInt("hp75-drive",hp75Drive);state.putInt("page",page);state.putBoolean("paused",paused);state.putBoolean("card-text",cardText);state.putBoolean("settings-open",settingsScreen!=null&&settingsScreen.isShowing());if(registerEditor!=null)state.putString("register-drafts",registerEditor.save());
 state.putBundle("program-draft",programMemory.saveDraft());
 state.putString("wand-input",wandInput);
}
@Override protected void onRestoreInstanceState(Bundle state){
 super.onRestoreInstanceState(state);
 boolean wantedPause=state.getBoolean("paused",paused);paused=wantedPause;
 page=state.getInt("page",0);
 if(handle!=0){
  pause(handle,paused||!resumed);showPage(page==1&&!hasBack?0:page);
  // Debugger refresh observes the temporary lifecycle stop. Keep the user's
  // requested running state for onResume instead of adopting that stop.
  paused=wantedPause;
  if(state.getBoolean("settings-open"))showSettings();
 }
}
/** Zoomable back-label page: pinch-zoom and pan when zoomed; at fit scale a
 * horizontal swipe still flips pages, so label text can be enlarged without
 * losing the navigation gesture. */
/** The back page's view. The back is vector, painted by
 * the core at the size it is shown: source is the whole label painted to fit
 * the view, and while zoomed the visible part is painted again at the zoom
 * once a pinch or pan settles (150 ms), so the label is sharp at any size and
 * zoom. Until then the fitted paint is scaled. */
private final class BackZoomView extends View {
 private final String model;private String label;private int designW,designH;
 Bitmap source;private float sourceScale;
 private Bitmap detail;private float detailScale,detailX,detailY;private int detailLeft,detailTop;
 private final Runnable sharpen=this::renderDetail;
 private final Paint paint=new Paint(Paint.FILTER_BITMAP_FLAG);
 private final ScaleGestureDetector pinch=new ScaleGestureDetector(MainActivity.this,new ScaleGestureDetector.SimpleOnScaleGestureListener(){
  @Override public boolean onScale(ScaleGestureDetector d){
   if(pinchZoomDisabled())return true;
   float next=Math.max(minScale,Math.min(8,scale*d.getScaleFactor()));
   posX=d.getFocusX()-(d.getFocusX()-posX)*(next/scale);
   posY=d.getFocusY()-(d.getFocusY()-posY)*(next/scale);
   scale=next;clampTranslation();invalidate();return true;
  }
 });
 private float scale=1,minScale=1,posX,posY,lastX,lastY;
 BackZoomView(String labelModel,int[] design){super(MainActivity.this);model=labelModel;label=labelModel;designW=design[0];designH=design[1];}
 boolean zoomed(){return scale>minScale*1.01f;}
 /* The label for the view's own shape - a Voyager's regions
    stacked when the view is tall - rechosen as rotation relayouts the view. */
 private void orient(boolean portrait){
  String id=backOrient(model,portrait);
  if(id.equals(label))return;
  int[] design=backDesignSize(id);
  if(design==null||design.length<2||design[0]<=0||design[1]<=0)return;
  label=id;designW=design[0];designH=design[1];source=null;detail=null;scale=1;
 }
 private Bitmap paint(float at,int x,int y,int w,int h){
  int[] p=backView(label,at,x,y,w,h);
  return p==null||p.length!=w*h?null:Bitmap.createBitmap(p,0,w,w,h,Bitmap.Config.ARGB_8888);
 }
 @Override protected void onSizeChanged(int w,int h,int ow,int oh){
  if(w<=0||h<=0)return;
  orient(h>w);
  float fit=Math.min((float)w/designW,(float)h/designH);
  minScale=fit;
  if(scale<=minScale||scale==1){scale=minScale;posX=posY=0;}
  Bitmap fitted=paint(fit,0,0,Math.max(1,Math.round(designW*fit)),Math.max(1,Math.round(designH*fit)));
  if(fitted!=null){source=fitted;sourceScale=fit;}
  detail=null;clampTranslation();
 }
 private void clampTranslation(){
  if(getWidth()==0)return;
  float w=designW*scale,h=designH*scale;
  posX=w>=getWidth()?Math.max(getWidth()-w,Math.min(0,posX)):(getWidth()-w)/2;
  posY=h>=getHeight()?Math.max(getHeight()-h,Math.min(0,posY)):(getHeight()-h)/2;
 }
 /** The visible part of the label at the current zoom, painted by the core. */
 private void renderDetail(){
  if(source==null||scale<=sourceScale*1.001f||getWidth()==0)return;
  int left=Math.max(0,Math.round(posX)),top=Math.max(0,Math.round(posY));
  int x=left-Math.round(posX),y=top-Math.round(posY);
  int w=Math.min(getWidth()-left,Math.round(designW*scale)-x),h=Math.min(getHeight()-top,Math.round(designH*scale)-y);
  if(w<1||h<1)return;
  Bitmap part=paint(scale,x,y,w,h);if(part==null)return;
  if(detail!=null)detail.recycle();
  detail=part;detailScale=scale;detailX=posX;detailY=posY;detailLeft=left;detailTop=top;invalidate();
 }
 @Override protected void onDraw(Canvas canvas){
  if(source==null)return;
  if(detail!=null&&detailScale==scale&&detailX==posX&&detailY==posY){canvas.drawBitmap(detail,detailLeft,detailTop,null);return;}
  canvas.save();canvas.translate(posX,posY);canvas.scale(scale/sourceScale,scale/sourceScale);
  canvas.drawBitmap(source,0,0,paint);canvas.restore();
  if(scale>sourceScale*1.001f){removeCallbacks(sharpen);postDelayed(sharpen,150);}
 }
 @Override public boolean onTouchEvent(MotionEvent event){
  pinch.onTouchEvent(event);
  int action=event.getActionMasked();
  if(pinch.isInProgress())return true;
  if(action==MotionEvent.ACTION_MOVE&&zoomed()){
   posX+=event.getX()-lastX;posY+=event.getY()-lastY;clampTranslation();invalidate();
  }
  lastX=event.getX();lastY=event.getY();
  return true;
 }
 @Override public boolean performClick(){super.performClick();return true;}
}

 /** Shortcut icon background. */
 static final int BACKGROUND=Color.rgb(35,35,35);
 private final class Calculator extends View {
  Bitmap bitmap=Bitmap.createBitmap(width(handle),height(handle),Bitmap.Config.ARGB_8888);
  final Paint paint=new Paint(Paint.FILTER_BITMAP_FLAG);
 final RectF dst=new RectF();boolean active=true;
 final CardBand cardBand=new CardBand();
 /* The core bakes the paper into the face bitmap with nearest
    sampling at skin resolution (168 dots onto e.g. 222 px on the HP-97), and
    scaling the face only blurs that. Redraw the paper rectangle from the
    unscaled dot image with filtered scaling at screen resolution. The face
    bitmap itself (np_paper_render) is unchanged. */
 Bitmap paperDots;long paperKey=Long.MIN_VALUE;
/* The font layer over the dots, and its cache key (the
   dots' key plus the layer size; rebuilt only once a gesture settles).
   The font mode is exclusive.
    Each cell the font draws is emptied from the dot image itself before it
   is scaled (PaperCells.withoutFontCells, with the dots' key holding the
   font state), so the ROM glyphs the font replaces are not drawn at all.
   They used to be drawn and covered at screen resolution, and zoomed in
   the scaled dots' blur showed half a dot beyond that cover. */
Bitmap paperFontLayer;long paperFontLayerKey=Long.MIN_VALUE;
final Paint paperInk=new Paint(Paint.FILTER_BITMAP_FLAG);{paperInk.setColor(0xff202020);}
final Paint paperPaint=new Paint(Paint.FILTER_BITMAP_FLAG);final RectF paperClip=new RectF(),paperDst=new RectF();
void forgetPaperCaches(){if(paperFontLayer!=null)paperFontLayer.recycle();paperFontLayer=null;paperFontLayerKey=Long.MIN_VALUE;}
 void drawPaper(Canvas canvas){
  int[] r=paperRect(handle);if(r==null||r[4]<=0||dst.width()<=0)return;
  /* The font layer is built and drawn, and the cells it draws emptied from
     the dots, only once a pinch or a splitter drag settles;
     during one the dots are drawn as they are. */
  boolean font=paperFontOn()&&PaperFont.available(MainActivity.this)&&!pinching&&!splitterDragging;
  long key=((long)paperRevision(handle)<<24)^((long)r[4]<<8)^handle;
  boolean blue=bluePrintColor();
  key=key*4+(font?1:0)+(blue?2:0);
  int[] text=null;
  if(paperDots==null||paperDots.getHeight()!=r[4]||key!=paperKey){
   int[] dots=paperDots(handle);if(dots==null||dots.length!=168*r[4])return;
   if(font){text=paperText(handle);PaperCells.withoutFontCells(dots,r[4],text,PaperFont.PAPER);}
   if(blue)colorPaperDots(dots,0xff202020);
   if(paperDots!=null)paperDots.recycle();
   paperDots=Bitmap.createBitmap(dots,168,r[4],Bitmap.Config.ARGB_8888);paperKey=key;
  }
  float sx=dst.width()/bitmap.getWidth(),sy=dst.height()/bitmap.getHeight();
  paperClip.set(dst.left+r[0]*sx,dst.top+r[1]*sy,dst.left+(r[0]+r[2])*sx,dst.top+(r[1]+r[3])*sy);
  /* The paper grows from the bottom of its rectangle; r[4] is the
     visible row count, and only that much of the rectangle (from its bottom
     edge up) shows paper. One dot is width/168 skin pixels in both axes. */
  float visibleHeight=r[4]*paperClip.width()/168f;
  paperClip.top=Math.max(paperClip.top,paperClip.bottom-visibleHeight);
  paperDst.set(paperClip.left,paperClip.top,paperClip.right,paperClip.top+visibleHeight);
  canvas.save();canvas.clipRect(paperClip);canvas.drawBitmap(paperDots,null,paperDst,paperPaint);
  /* With the font on, the decoded text is drawn in the HP
     font — the smooth style of Win32's paper — and the dots still show
     wherever the tape does not decode. */
  if(font){
   int width=Math.max(1,Math.round(paperDst.width())),full=Math.max(1,Math.round(paperDst.height()));
   long fontKey=key*31+width*1315423911L+full;
   if(paperFontLayer==null||fontKey!=paperFontLayerKey){
    if(text==null)text=paperText(handle);
    Bitmap layer=PaperFont.layer(MainActivity.this,text,width,full,paperDst.width()/168f,paperDst.height()/r[4],r[4]);
    if(paperFontLayer!=null)paperFontLayer.recycle();
    paperFontLayer=layer;paperFontLayerKey=layer!=null?fontKey:Long.MIN_VALUE;
   }
   if(paperFontLayer!=null){
    paperInk.setColor(blue?NAVY_INK:0xff202020);
    canvas.drawBitmap(paperFontLayer,null,paperDst,paperInk);
   }
  }
  canvas.restore();
 }

 Calculator(){super(MainActivity.this);setFocusableInTouchMode(true);requestFocus();}
 /* View > Virtual keyboard (the HP-75C): the device's keyboard types as a computer's does. A character
    goes to the HP-75 as space becomes available in its key buffer. Enter,
    Backspace and the other keys come as key events, through onKeyDown. No suggestions and no composing,
    so each key goes in as it is pressed, and no full-screen editor in landscape. */
 private boolean hp75(){return handle!=0&&(capabilities(handle)&CAP_HP75)!=0;}
 @Override public boolean onCheckIsTextEditor(){return hp75();}
 @Override public android.view.inputmethod.InputConnection onCreateInputConnection(android.view.inputmethod.EditorInfo out){
  if(!hp75())return null;
  out.inputType=android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD|
   android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
  out.imeOptions=android.view.inputmethod.EditorInfo.IME_ACTION_NONE|android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI|
   android.view.inputmethod.EditorInfo.IME_FLAG_NO_FULLSCREEN;
  return new android.view.inputmethod.BaseInputConnection(this,false){
   @Override public boolean commitText(CharSequence text,int cursor){
    if(text!=null)virtualText.append(text);
    drainVirtual();
    return true;
   }
   @Override public boolean deleteSurroundingText(int before,int after){
    for(int i=0;i<before;i++)virtualText.append('\b');
    drainVirtual();
    return true;
   }
   @Override public boolean performEditorAction(int action){virtualText.append('\r');drainVirtual();return true;}
   @Override public boolean sendKeyEvent(KeyEvent e){
    int key=e.getKeyCode();
    if(key!=KeyEvent.KEYCODE_ENTER&&key!=KeyEvent.KEYCODE_DEL)return super.sendKeyEvent(e);
    if(e.getAction()==KeyEvent.ACTION_DOWN){virtualText.append(key==KeyEvent.KEYCODE_ENTER?'\r':'\b');drainVirtual();}
    return true;
   }
  };
 }
 private final StringBuilder virtualText=new StringBuilder();
 private int virtualAt;
 private void clearVirtual(){virtualText.setLength(0);virtualAt=0;}
 private void drainVirtual(){
  if(virtualText.length()==0)return;
  if(view!=this||!hp75()){clearVirtual();return;}
  int room=hp75KeyRoom(handle);
  while(virtualAt<virtualText.length()&&room-->0){
   int c=virtualText.codePointAt(virtualAt);
   virtualAt+=Character.charCount(c);
   typeVirtual(c=='\n'?13:c);
  }
  if(virtualAt==virtualText.length())clearVirtual();
 }
 /** One character from the device's keyboard, pressed and released (the source is the virtual keyboard's). */
 private void typeVirtual(int c){
  if(handle==0||c<=0)return;
  quiet.input(System.nanoTime());
  if(hostKeyMapped(handle,c))pausedNotice();
  keyIdentity(handle,0x40000,c,true);keyIdentity(handle,0x40000,c,false);
 }
 /** The luminance of what lies behind the menu button (the face where
  *  it covers the button, else the background), for the button's tint. */
 private void sampleMenuTint(){
  if(menuButton==null||menuButton.getWidth()<=0||dst.width()<=0||getTranslationX()!=0)return;
  int[] at=new int[2],me=new int[2];menuButton.getLocationInWindow(at);getLocationInWindow(me);
  float bx=at[0]-me[0],by=at[1]-me[1],bw=menuButton.getWidth(),bh=menuButton.getHeight();double sum=0;
  int surround=getColor(R.color.calculator_surround);
  for(int i=0;i<3;i++)for(int j=0;j<3;j++){
   float x=bx+bw*MENU_DOTS_X[i],y=by+bh*MENU_DOTS_Y[j];int c=surround;
   if(dst.contains(x,y)){int px=(int)((x-dst.left)*bitmap.getWidth()/dst.width()),py=(int)((y-dst.top)*bitmap.getHeight()/dst.height());
    int f=bitmap.getPixel(Math.min(bitmap.getWidth()-1,Math.max(0,px)),Math.min(bitmap.getHeight()-1,Math.max(0,py))),a=Color.alpha(f);
    /* A face's transparent corners show the background. */
    c=Color.rgb((Color.red(f)*a+Color.red(c)*(255-a))/255,(Color.green(f)*a+Color.green(c)*(255-a))/255,(Color.blue(f)*a+Color.blue(c)*(255-a))/255);}
   sum+=(0.2126*Color.red(c)+0.7152*Color.green(c)+0.0722*Color.blue(c))/255.0;
  }
  tintMenuButton(sum/9);
 }
 /** The size an adaptive face renders at in a free area of rw x rh: at its design proportions
  *  when keep is on (the face that area's shape picks), times want (the detail zoom),
  *  bounded by the core's face limits and a sane bitmap. */
 int[] faceRenderSize(int rw,int rh,boolean keep,float want){
  if(keep){
   int[] design=designSize(handle,rw,rh);   // The face the view's shape picks, so rotation switches it
   if(design!=null&&design.length==2&&design[0]>0&&design[1]>0){
    float k=Math.min((float)rw/design[0],(float)rh/design[1]);
    rw=Math.max(64,Math.round(design[0]*k));rh=Math.max(64,Math.round(design[1]*k));
   }
  }
  int zw=Math.round(rw*want),zh=Math.round(rh*want);
  double pixels=(double)zw*zh;
  if(zw>8192||zh>8192||pixels>8e6){
   want=(float)(want*Math.min(8192.0/Math.max(1,Math.max(zw,zh)),Math.sqrt(8e6/Math.max(1,pixels))));
   zw=Math.round(rw*want);zh=Math.round(rh*want);
  }
  return new int[]{zw,zh};
 }
 /** A fingerprint of everything outside the core that the face's drawing depends on: where and how large it
     is drawn, the zoom and pan, the paper's look, the card's text, the spinner. A change draws it again. */
 long drawSignature(){
  long k=handle;
  k=k*31+getWidth();k=k*31+getHeight();
  k=k*31+Float.floatToIntBits(getTranslationX());
  k=k*31+Float.floatToIntBits(zoom);k=k*31+Float.floatToIntBits(panX);k=k*31+Float.floatToIntBits(panY);
  k=k*31+Float.floatToIntBits(detailZoom);
  k=k*31+layoutArmed;k=k*31+(pinching?1:0)+(panning?2:0)+(splitterDragging?4:0)+(cardText?8:0)+(iconPending?16:0);
  k=k*31+(bluePrintColor()?1:0)+(paperFontOn()?2:0)+(keepProportions()?4:0);
  k=k*31+(skin==null?0:skin.hashCode());
  k=k*31+cardRevision(handle);k=k*31+insertedRevision;
  int[] at=new int[2];getLocationInWindow(at);k=k*31+at[0];k=k*31+at[1];
  if(menuButton!=null){menuButton.getLocationInWindow(at);k=k*31+at[0];k=k*31+at[1];k=k*31+menuButton.getWidth();k=k*31+menuButton.getHeight();}
  WindowInsets insets=getRootWindowInsets();
  if(insets!=null){k=k*31+insets.getSystemWindowInsetLeft();k=k*31+insets.getSystemWindowInsetTop();
   k=k*31+insets.getSystemWindowInsetRight();k=k*31+insets.getSystemWindowInsetBottom();}
  k=k*31+(getActionBar()==null?0:getActionBar().getHeight());
  View decor=getWindow().getDecorView();k=k*31+decor.getWidth();k=k*31+decor.getHeight();
  return k;
 }
 long drawnSignature=Long.MIN_VALUE;
 /* The audit (tests only): while a frame is not drawn, what drawing it would show must equal the frame on
    screen. Each real draw, with the audit on, is also drawn into a bitmap (auditSnapshot) as what the screen
    shows; every frame that is not drawn is drawn into another and compared with it. A difference is a miss:
    one for each stretch of frames that differ (auditMissFrames counts the frames), until a real draw or an
    equal frame ends it. The first one is kept (auditMissShown, auditMissNow, where it was) for the test to save. */
 private Bitmap auditShown,auditNow;private boolean auditing,auditHave,auditInMiss;private int auditStreak;
 private void forgetIfAsked(){if(auditForget){auditHave=false;auditForget=false;}}
 void auditSnapshot(){
  forgetIfAsked();
  if(!auditDraw||auditing||handle==0||getWidth()<=0||getHeight()<=0)return;
  if(auditShown==null||auditShown.getWidth()!=getWidth()||auditShown.getHeight()!=getHeight())
   auditShown=Bitmap.createBitmap(getWidth(),getHeight(),Bitmap.Config.ARGB_8888);
  long keep=drawnSignature;int count=framesDrawn;
  auditShown.eraseColor(0);auditing=true;try{draw(new Canvas(auditShown));}finally{auditing=false;}
  drawnSignature=keep;framesDrawn=count;auditHave=true;auditInMiss=false;auditStreak=0;MainActivity.auditBaselines++;
 }
 void audit(boolean drawing){
  forgetIfAsked();
  if(drawing||handle==0||getWidth()<=0||getHeight()<=0||!auditHave||auditShown==null)return;
  if(auditShown.getWidth()!=getWidth()||auditShown.getHeight()!=getHeight()){auditHave=false;return;}
  long keep=drawnSignature;int count=framesDrawn;
  if(auditNow==null||auditNow.getWidth()!=getWidth()||auditNow.getHeight()!=getHeight())
   auditNow=Bitmap.createBitmap(getWidth(),getHeight(),Bitmap.Config.ARGB_8888);
  auditNow.eraseColor(0);auditing=true;try{draw(new Canvas(auditNow));}finally{auditing=false;}
  drawnSignature=keep;framesDrawn=count;
  auditChecks++;
  if(auditNow.sameAs(auditShown)){auditInMiss=false;auditStreak=0;MainActivity.trace("=");return;}
  MainActivity.trace("!");
  /* a draw some explicit invalidate asked for lands one frame later: a difference counts as a miss only when it is
     still there, with no real draw between, in the next frame too */
  if(++auditStreak<2)return;
  auditMissFrames++;
  if(auditInMiss)return;
  auditInMiss=true;auditMisses++;
  if(auditFirstMiss.isEmpty()){
   int w=getWidth(),h=getHeight(),x0=w,y0=h,x1=-1,y1=-1,n=0;int[] p=new int[w],q=new int[w];
   for(int y=0;y<h;y++){auditShown.getPixels(p,0,w,0,y,w,1);auditNow.getPixels(q,0,w,0,y,w,1);
    for(int x=0;x<w;x++)if(p[x]!=q[x]){n++;x0=Math.min(x0,x);x1=Math.max(x1,x);y0=Math.min(y0,y);y1=Math.max(y1,y);}}
   auditFirstMiss=model+" at check "+auditChecks+" after events ["+MainActivity.traceText()+"]: "+n+" pixels differ in x "+x0+" to "+x1+", y "+y0+" to "+y1+" of "+w+" x "+h;
   auditMissShown=auditShown.copy(Bitmap.Config.ARGB_8888,false);auditMissNow=auditNow.copy(Bitmap.Config.ARGB_8888,false);
  }
 }
 /** Whether the face would look different from the last one drawn. */
 boolean wantsDraw(){
  if(handle==0)return false;
  if(needsDraw(handle)){MainActivity.wantedByCore++;MainActivity.trace("C");return true;}
  if(drawSignature()!=drawnSignature){MainActivity.wantedBySignature++;MainActivity.trace("S");return true;}
  MainActivity.trace("n");
  return false;
 }
 @Override protected void onDraw(Canvas canvas){
  if(handle==0)return;
  if(!auditing)framesDrawn++;
  MainActivity.trace(auditing?"d":"D");
  // API 35 lays content behind system bars and the native action bar. On older
  // versions the content may already be inset, so account for its actual origin.
  int[] location=new int[2];getLocationInWindow(location);
  location[0]-=Math.round(getTranslationX());
  WindowInsets insets=getRootWindowInsets();
  int insetTop=insets==null?0:insets.getSystemWindowInsetTop();
  int insetBottom=insets==null?0:insets.getSystemWindowInsetBottom();
  int insetLeft=insets==null?0:insets.getSystemWindowInsetLeft();
  int insetRight=insets==null?0:insets.getSystemWindowInsetRight();
  int bar=getActionBar()==null?0:getActionBar().getHeight();
  int left=Math.max(0,insetLeft-location[0]),top=Math.max(0,insetTop+bar-location[1]);
  int right=Math.min(getWidth(),getWindow().getDecorView().getWidth()-insetRight-location[0]);
  int bottom=Math.min(getHeight(),getWindow().getDecorView().getHeight()-insetBottom-location[1]);
 /* An adaptive face (doc/native/adaptive-skins-poc.md) is laid out and rendered
    by the core at the free area, so it is drawn 1:1 and touch mapping is the
    identity; bitmap skins keep their uniform fit. Keeping
    the default proportions renders the face at its design ratio inside the
    free area instead (the face's own background fills what is left).
    While zoomed an adaptive face renders sharp at the
    zoomed size once the gesture settles; until then the last render is
    scaled, as a bitmap skin always is. */
 /* While the splitter is dragged at the fit zoom the raster is held —
    the core laid the face out again for every pixel of the drag — and is stretched below onto
    the area as the face fills it; the lift draws one raster at the settled size (splitter()).
    Mid-drag the face is laid out again only where the area's shape would show the model's
    other face. */
 int[] from=null,to=null;boolean held=false;
 if(adaptive(handle)&&right-left>0&&bottom-top>0){
  int areaW=right-left,areaH=bottom-top,windowW=getWindow().getDecorView().getWidth(),windowH=getWindow().getDecorView().getHeight();
  int[] size=faceRenderSize(areaW,areaH,keepProportions(),detailZoom);
  int zw=size[0],zh=size[1];
  if(splitterDragging&&zoom<=1.001f&&(to=faceRect(handle,zw,zh))!=null
     &&(from=faceRect(handle,bitmap.getWidth(),bitmap.getHeight()))!=null
     &&from[4]==to[4]&&to[4]==visibleFaceOrientation(handle))held=true;
  else{
   // Unlock can change the face without changing the render dimensions.
   // The core skips layout when both the face and dimensions already match.
   /* A layout expected to take over 300 ms shows the spinner first. That frame and
      the next draw the face as it is (a newly opened face's thumbnail, scaled) while the
      spinner appears; the one after lays the face out, the spinner turning meanwhile. */
   boolean resize=zw!=width(handle)||zh!=height(handle);
   /* Back to the size shown before (a rotation back), the core takes the
      faceplate it kept instead of painting: no spinner, and not a layout time to learn from. */
   int kept=resize?renderSizeKept(handle,zw,zh):0;   // 2 while painted ahead, waited for
   /* A zoom step paints the faceplate at the new zoom in the background
      (np_paint_soon, at the UI thread's priority) while the raster shown is scaled, as during the pinch, and takes it once
      painted: no spinner, and the calculator keeps answering meanwhile. Only a change of zoom
      does this; a new area (a rotation, the side pane) is laid out as before. */
   boolean zoomStep=resize&&kept!=1&&detailZoom!=rasterZoom&&areaW==rasterAreaW&&areaH==rasterAreaH;
   if(zoomStep&&(kept==2||zoomAhead(zw,zh))){
    postInvalidateDelayed(16);
   }else if(resize&&kept!=1&&layoutArmed==0&&faceLayoutMillis((double)zw*zh)>300){
    layoutArmed=1;faceProgress(true);postInvalidateOnAnimation();
   }else if(resize&&layoutArmed==1){
    layoutArmed=2;postInvalidateOnAnimation();
   }else{
    long start=System.nanoTime();
    setRenderSize(handle,zw,zh);
    if(resize)faceLaidOut((System.nanoTime()-start)/1e6,(double)zw*zh,kept);
    if(resize&&zoomAheadW==zw&&zoomAheadH==zh)
     android.util.Log.i("Nonpareil","zoomed faceplate "+zw+" x "+zh+" painted in the background in "+Math.round((start-zoomAheadStart)/1e6)+" ms");
    zoomAheadW=zoomAheadH=0;
    rasterZoom=detailZoom;rasterAreaW=areaW;rasterAreaH=areaH;
    if(layoutArmed!=0){layoutArmed=0;faceProgress(false);}
    if(zoom<=1.001f&&detailZoom<=1.001f){
     rememberFaceArea(windowW,windowH,areaW,areaH);
     if(resize)post(()->paintOtherOrientation(windowW,windowH,areaW,areaH));   // after this frame is drawn
    }
   }
   if(bitmap.getWidth()!=width(handle)||bitmap.getHeight()!=height(handle)){
    bitmap.recycle();bitmap=Bitmap.createBitmap(width(handle),height(handle),Bitmap.Config.ARGB_8888);
   }
  }
 }
 paperStyle(handle,bluePrintColor(),paperFontOn()&&PaperFont.available(MainActivity.this));
 render(handle,bitmap); // Simulation time advances in the activity frame callback.
 float w,h;
 if(held){   // the face's rectangle in the held raster → the rectangle it takes in the area now
  float kx=(float)to[2]/from[2],ky=(float)to[3]/from[3];
  w=bitmap.getWidth()*kx;h=bitmap.getHeight()*ky;
  fitLeft=left+to[0]-from[0]*kx;fitTop=top+to[1]-from[1]*ky;
 }else{
  float scale=Math.min((float)Math.max(0,right-left)/bitmap.getWidth(),(float)Math.max(0,bottom-top)/bitmap.getHeight());
  w=bitmap.getWidth()*scale;h=bitmap.getHeight()*scale;
 }
 /* When a bitmap face leaves vertical room, place it below the
    overlaid menu button so the button never covers the display. */
 int reserve=dp(46);
 if(!adaptive(handle)&&bottom-top-h>=reserve)top+=reserve;
 areaLeft=left;areaTop=top;areaRight=right;areaBottom=bottom;
 if(!held){fitLeft=left+(right-left-w)/2;fitTop=top+(bottom-top-h)/2;}fitWidth=w;fitHeight=h;
 // A raster as large as it is shown goes on whole pixels: half a pixel off, it is drawn soft.
 if(w==bitmap.getWidth()&&h==bitmap.getHeight()){fitLeft=Math.round(fitLeft);fitTop=Math.round(fitTop);}
 if(zoom<=1.001f){   // at fit, centred exactly as before
  zoom=1;panX=fitLeft;panY=fitTop;
  dst.set(fitLeft,fitTop,fitLeft+w,fitTop+h);
 }else{
  clampPan();
  dst.set(panX,panY,panX+w*zoom,panY+h*zoom);
 }
 // At a physical integer scale keep bitmap pac pixels on the device grid.
 boolean bitmapPac=skin!=null && skin.startsWith("pac-") && !adaptive(handle);
 int multiple=Math.round(dst.width()/bitmap.getWidth());
 boolean exact=bitmapPac && multiple>=1 && dst.width()==multiple*bitmap.getWidth()
     && dst.height()==multiple*bitmap.getHeight();
 if(exact)dst.offsetTo(Math.round(dst.left),Math.round(dst.top));
 paint.setFilterBitmap(!exact);
 canvas.drawBitmap(bitmap,null,dst,paint);
  sampleMenuTint();
  if(iconPending&&layoutArmed==0){iconPending=false;saveShortcutIcon(model,standardOrientationFace(bitmap));}   /* The model's default orientation */
  drawPaper(canvas);
  syncInsertedCard();
  String[] card=insertedCard;
  int[] geometry=cardBandGeometry(handle);
  CardArt art=cardArt;
  cardBand.showText=cardText;
  cardBand.hp65=card!=null&&"65".equals(card[11]);
  cardBand.handheld=!"97".equals(model);
  cardBand.draw(canvas,dst,bitmap.getWidth(),bitmap.getHeight(),geometry,card,art);
  setContentDescription(card==null?null:"Active card: "+Arrays.toString(Arrays.copyOf(card,7)));
  if(!auditing)drawnSignature=drawSignature();   // after the card and the spinner settled above
  if(!auditing)auditSnapshot();
 }
  /* A horizontal swipe anywhere on the calculator changes page, and
     a swipe that starts on a key never presses it. A touch on a key or switch
     is pressed as soon as it is known not to be a swipe: when the finger
     lifts (the core keeps a minimum key time), when it stays put for the tap
     timeout, when it moves vertically, or when a second finger lands. Moving
     sideways past the touch slop first lets the pager intercept and the key is never
     pressed. A touch anywhere else (the display, the faceplate, the margins)
     is a swipe candidate whose plain tap reaches the calculator unchanged. */
  int skinX(float x){return (int)Math.floor((x-dst.left)*bitmap.getWidth()/dst.width());}
  int skinY(float y){return (int)Math.floor((y-dst.top)*bitmap.getHeight()/dst.height());}
  boolean onControl(float x,float y){return handle!=0&&dst.width()>0&&dst.contains(x,y)&&controlAt(handle,skinX(x),skinY(y));}
  boolean keyPending;int pendingX,pendingY,pendingId;float keyStartX,keyStartY;long keyDownAt,keyCommitAt,tapCredit;
  /* A key decided late keeps the length the finger held it: its release
     waits until it has been down as long as the touch lasted. Nut models
     (HP-41, Voyagers) read held keys directly, so a key pressed and released
     in the same instant would be missed. A new touch flushes it first. */
  private final ArrayList<Runnable> delayedReleases=new ArrayList<>();
  /** A touched key is still to be pressed or let go. */
  boolean keyWaiting(){return keyPending||!delayedReleases.isEmpty()||virtualText.length()!=0;}
  private void releaseAfter(int id,long delay){
   cancelLongPress(id);
   Runnable r=new Runnable(){@Override public void run(){delayedReleases.remove(this);releasePointer(id);}};
   delayedReleases.add(r);postDelayed(r,Math.max(1,delay));
  }
  private void flushRelease(){for(Runnable r:new ArrayList<>(delayedReleases)){removeCallbacks(r);r.run();}}
  private void dropReleases(){for(Runnable r:delayedReleases)removeCallbacks(r);delayedReleases.clear();}
  private void releasePointer(int id){
   if(handle==0)return;
   if(rollover(handle)){cancelLongPress(id);pointerId(handle,id,0,0,false);}
   else pointer(handle,0,0,false);
  }
  /** Key touches decided as swipes (never pressed), for tests. */
  int keySwipes;
  /* Pinch zoom and pan, as the back faceplate page's
     BackZoomView. zoom multiplies the fitted placement (1 is the fit, 8 the
     most); panX/panY place the shown face's top-left corner in view
     coordinates, clamped so a zoomed face covers the free area. At fit the
     face is centred exactly as before and swipes still flip pages. */
  float zoom=1,panX,panY;
  /* The fit placement and the free area of the last draw (pan clamping). */
  float fitLeft,fitTop,fitWidth,fitHeight,areaLeft,areaTop,areaRight,areaBottom;
  /* Hold the raster size during a pinch. The canvas scales that bitmap
     until the last finger leaves, then re-rasterize at the settled zoom. */
  float detailZoom=1;
  int layoutArmed;   /* 1, 2 while the spinner shows before a long layout */
  /* The detail zoom and free area the raster was laid out for, and the size
     being painted in the background for a zoom step (0: none) since zoomAheadStart. */
  float rasterZoom=1;int rasterAreaW,rasterAreaH,zoomAheadW,zoomAheadH;long zoomAheadStart;
  boolean zoomAhead(int zw,int zh){
   if(!paintSoon(handle,zw,zh))return false;   // no paint thread here: laid out at once, as before
   zoomAheadW=zw;zoomAheadH=zh;zoomAheadStart=System.nanoTime();
   return true;
  }
  final Runnable sharpen=()->{detailZoom=zoom;invalidate();};
  boolean pinching,panning;float lastPanX,lastPanY;
  private float moveX,moveY;private boolean commitLater;
  /* When a key or switch touch last lifted. */
  private long keyLiftAt=Long.MIN_VALUE/2;
  /** How far a finger must move from where it went down before the face swipes
   *  (or, zoomed, pans): 4 touch slops (32 dp), so a sloppy press stays a press;
   *  6 (48 dp) within half a second of the last key, when typing is under way. */
  boolean recentKey(long downTime){return downTime-keyLiftAt<500;}
  float swipeDistance(long downTime){
   return ViewConfiguration.get(MainActivity.this).getScaledTouchSlop()*(recentKey(downTime)?6:4);
  }
  private float swipeStartX,swipeStartY;
  private boolean faceTap,displayGesture;
  final ZoomGesture zoomGesture=new ZoomGesture(ViewConfiguration.get(MainActivity.this),getResources().getDisplayMetrics().density,new ZoomGesture.Listener(){
   @Override public boolean onKey(float x,float y){return onControl(x,y);}
   @Override public void zoomStarted(){removeCallbacks(sharpen);pinching=true;cancelTouchesForPinch();}
   @Override public void zoom(float factor,float x,float y){
    float next=Math.max(1,Math.min(8,zoom*factor));
    if(next<=1.001f){zoom=1;panX=panY=0;invalidate();return;}
    float k=next/zoom;   // the face point under the focus stays under it
    panX=x-(x-panX)*k;
    panY=y-(y-panY)*k;
    zoom=next;clampPan();invalidate();
   }
  });
  void clampPan(){
   if(fitWidth<=0)return;
   float w=fitWidth*zoom,h=fitHeight*zoom;
   panX=w>=areaRight-areaLeft?Math.max(areaRight-w,Math.min(areaLeft,panX)):areaLeft+((areaRight-areaLeft)-w)/2;
   panY=h>=areaBottom-areaTop?Math.max(areaBottom-h,Math.min(areaTop,panY)):areaTop+((areaBottom-areaTop)-h)/2;
  }
  /** A pinch takes the fingers back from the calculator: pending and held
      keys, switch slides and page swipes are cancelled so the zoom starts
      from a clean state. */
  void cancelTouchesForPinch(){
   dropKey();pendingSecond=-1;
   android.view.Choreographer.getInstance().removeFrameCallback(secondCommit);
   cancelAllLongPress();dropReleases();
   slideId=-1;displayGesture=false;faceTap=false;panning=false;
   releaseInput(handle);
  }
  /* With rollover (two-key chords), a second finger is either another key
     or the start of a pinch. Its press waits the tap timeout (as a single
     key's does); a pinch that begins first cancels it. -1: none pending. */
  int pendingSecond=-1,pendingSecondX,pendingSecondY;private long secondDownAt;
  final android.view.Choreographer.FrameCallback secondCommit=t->commitSecond();
  void commitSecond(){
   android.view.Choreographer.getInstance().removeFrameCallback(secondCommit);
   if(pendingSecond<0)return;
   int id=pendingSecond;pendingSecond=-1;
   if(handle==0||pinching)return;
   if(pointOnKey(handle,pendingSecondX,pendingSecondY)){pausedNotice();keyHaptic(this);}
   inputTime(handle,secondDownAt);
   pointerId(handle,id,pendingSecondX,pendingSecondY,true);
   armLongPress(id);
  }
  /* A second finger that lifts before its press was made: a quick tap. Press
     it now and hold it as long as the finger was down. (It was left pending:
     lost if the other finger was still down, else pressed after the finger
     had gone and never released.) */
  void liftSecond(long upAt){
   int id=pendingSecond;commitSecond();releaseAfter(id,upAt-secondDownAt);
  }
  /* The timed press runs as a frame callback: within a frame, input that has
     already arrived is handled first, so a move that came in time wins. */
  private final android.view.Choreographer.FrameCallback keyCommit=t->commitAfterTap();
  /* The tap timeout (100 ms) has passed. A finger that has moved past the slop
     the way a gesture goes - sideways for a swipe, up or down for a
     double-tap-slide, any way to pan - gets 150 ms more to reach that
     gesture's distance. */
  private void commitAfterTap(){
   float x=Math.abs(moveX),y=Math.abs(moveY),slop=ViewConfiguration.get(MainActivity.this).getScaledTouchSlop();
   if(keyPending&&!commitLater&&Math.max(x,y)>slop&&(zoom>1.01f||x>2*y||zoomGesture.slideCandidate()&&y>2*x)){
    commitLater=true;android.view.Choreographer.getInstance().postFrameCallbackDelayed(keyCommit,150);
   }else commitKey();
  }
  void commitKey(){
   if(!keyPending)return;
   keyCommitAt=android.os.SystemClock.uptimeMillis();
   keyPending=false;android.view.Choreographer.getInstance().removeFrameCallback(keyCommit);
   if(handle==0)return;
   if(pointOnKey(handle,pendingX,pendingY)){pausedNotice();keyHaptic(this);}
   if(rollover(handle)){
    inputTime(handle,keyDownAt);
    pointerId(handle,pendingId,pendingX,pendingY,true);
    // The long-press latch still counts 500 ms from the touch.
    armLongPress(pendingId,keyDownAt+500,0);
   }else pointer(handle,pendingX,pendingY,true);
  }
  void dropKey(){keyPending=false;android.view.Choreographer.getInstance().removeFrameCallback(keyCommit);}
  /* A touch that goes down on an OFF/ON switch slides
     it. It is pressed at once (never a page swipe), its moves go to the core,
     which switches only when the finger slides across the switch, and it is
     released when the finger lifts. -1: no slide. */
  int slideId=-1,slideTouch;
 @Override public boolean onTouchEvent(android.view.MotionEvent event){
  if(handle==0||dst.width()==0)return true;int action=event.getActionMasked();
  float slop=ViewConfiguration.get(MainActivity.this).getScaledTouchSlop();
  if((action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_POINTER_UP)&&!displayGesture&&!pinching)keyLiftAt=event.getEventTime();
  if(!pinchZoomDisabled())zoomGesture.onTouchEvent(event);
  /* A zoom gesture owns the fingers from the moment it begins
     (zoomStarted cancels whatever the calculator was doing with them)
     until they all leave; the zoom stays, and later drags pan. */
  if(pinching){
   if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL){
    pinching=false;
    if(adaptive(handle)&&zoom!=detailZoom)postDelayed(sharpen,150);
   }
   return true;
  }
  if(slideId>=0){
   if(action==MotionEvent.ACTION_MOVE){
    int i=event.findPointerIndex(slideTouch);
    if(i>=0)pointerMove(handle,slideId,skinX(event.getX(i)),skinY(event.getY(i)));
   }else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL){
    releasePointer(slideId);slideId=-1;performClick();
   }
   return true;
  }
  if(action==MotionEvent.ACTION_DOWN&&handle!=0&&dst.contains(event.getX(),event.getY())&&
     powerSwitchAt(handle,skinX(event.getX()),skinY(event.getY()))){
   dropKey();flushRelease();
   int x=skinX(event.getX()),y=skinY(event.getY());
   slideTouch=event.getPointerId(0);
   if(rollover(handle)){slideId=slideTouch;pointerId(handle,slideId,x,y,true);}
   else{slideId=0;pointer(handle,x,y,true);}
   return true;
  }
  if(action==MotionEvent.ACTION_DOWN){
   dropKey();flushRelease();
   lastPanX=event.getX();lastPanY=event.getY();panning=false;moveX=moveY=0;commitLater=false;
   displayGesture=!onControl(event.getX(),event.getY());
   if(displayGesture){swipeStartX=event.getX();swipeStartY=event.getY();faceTap=true;}
   else{
    keyPending=true;pendingX=skinX(event.getX());pendingY=skinY(event.getY());pendingId=event.getPointerId(0);
    keyStartX=event.getX();keyStartY=event.getY();keyDownAt=event.getEventTime();
    android.view.Choreographer.getInstance().postFrameCallbackDelayed(keyCommit,Math.max(0,ViewConfiguration.getTapTimeout()-tapCredit));
    tapCredit=0;
   }
  }else if((action==MotionEvent.ACTION_POINTER_DOWN||action==MotionEvent.ACTION_POINTER_UP)&&rollover(handle)&&!displayGesture){
   int i=event.getActionIndex();
   int id=event.getPointerId(i);
   if(action==MotionEvent.ACTION_POINTER_DOWN){
    commitKey(); // two fingers: not a swipe
    if(pendingSecond>=0)commitSecond(); // a third finger: the second was no pinch
    flushRelease();   // the new finger may reuse a pointer's number
    pendingSecond=id;secondDownAt=event.getEventTime();pendingSecondX=skinX(event.getX(i));pendingSecondY=skinY(event.getY(i));
    android.view.Choreographer.getInstance().postFrameCallbackDelayed(secondCommit,ViewConfiguration.getTapTimeout());
   }else{
    if(pendingSecond==id)liftSecond(event.getEventTime());
    else{pointerId(handle,id,0,0,false);cancelLongPress(id);}
   }
  }else if(action==MotionEvent.ACTION_MOVE&&panning){
   panX+=event.getX()-lastPanX;panY+=event.getY()-lastPanY;
   lastPanX=event.getX();lastPanY=event.getY();clampPan();invalidate();
  }else if(action==MotionEvent.ACTION_MOVE&&zoom>1.01f&&(keyPending||displayGesture)){
   /* Zoomed: a drag pans, never a swipe, from where it has gone the swipe's distance. */
   float x=event.getX(),y=event.getY();
   moveX=x-(keyPending?keyStartX:swipeStartX);moveY=y-(keyPending?keyStartY:swipeStartY);
   if(Math.max(Math.abs(moveX),Math.abs(moveY))>slop)faceTap=false;
   if(Math.max(Math.abs(moveX),Math.abs(moveY))>swipeDistance(event.getDownTime())
      &&!(zoomGesture.slideCandidate()&&Math.abs(moveY)>2*Math.abs(moveX))){
    dropKey();panning=true;lastPanX=x;lastPanY=y;
   }
  }else if(action==MotionEvent.ACTION_MOVE&&!displayGesture&&keyPending){
   /* The pager takes a swipe before this view sees it; until then the key
      stays pending. A move mostly up or down is a press. */
   moveX=event.getX()-keyStartX;moveY=event.getY()-keyStartY;
   if(Math.abs(moveY)>slop&&Math.abs(moveY)>=Math.abs(moveX)&&!zoomGesture.slideCandidate())commitKey();
  }else if(action==MotionEvent.ACTION_MOVE&&displayGesture&&faceTap){
   float dx=event.getX()-swipeStartX,dy=event.getY()-swipeStartY;
   if(Math.abs(dx)>slop||Math.abs(dy)>slop)faceTap=false;
  }else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL){
   panning=false;
   if(displayGesture){
    if(action==MotionEvent.ACTION_UP){
     if(faceTap){ // Plain tap off the keys still reaches the calculator unchanged,
      // except on the card band: a card with a drawing switches between its diagram and its text.
      if(cardBand.switchable&&cardBand.band!=null&&cardBand.band.contains(event.getX(),event.getY())){cardText=!cardText;invalidate();performClick();}
      else if(printedPaperAt(handle,skinX(swipeStartX),skinY(swipeStartY))&&
              printedPaperAt(handle,skinX(event.getX()),skinY(event.getY()))){performClick();confirmPaperTear(null);}
      else{pointer(handle,skinX(event.getX()),skinY(event.getY()),true);pointer(handle,0,0,false);performClick();}
     }
    }
    faceTap=false;displayGesture=false;
   }else if(action==MotionEvent.ACTION_CANCEL){
    dropReleases();pendingSecond=-1;
    cancelAllLongPress();if(keyPending)dropKey();else releaseInput(handle);
   }else{
    boolean late=keyPending;
    commitKey(); // a tap: press now; release below
    int id=event.getPointerId(event.getActionIndex());
    long held=event.getEventTime()-keyDownAt,down=android.os.SystemClock.uptimeMillis()-keyCommitAt;
    if(pendingSecond==id)liftSecond(event.getEventTime());
    else if(late||id==pendingId&&down<held)releaseAfter(id,held-down);
    else releasePointer(id);
    performClick();
   }
  }
  return true;
 }
  @Override public boolean performClick(){super.performClick();return true;}
  // Long-press (about 500 ms) latches a key down, with haptic feedback
  // (keyboard-mapping.md). Swipes stay with the view gestures.
  private final android.util.SparseArray<Runnable> longPress=new android.util.SparseArray<>();
  // A main thread that stood still runs an overdue message before it hears of a finger lifted meanwhile, and a
  // tap would latch its key: a late one waits a moment for the touch events, twice at most.
  private static final int LONG_PRESS_LATE=50;
  private void armLongPress(int id){armLongPress(id,android.os.SystemClock.uptimeMillis()+500,0);}
  private void armLongPress(int id,long due,int waits){
   cancelLongPress(id);
   Runnable r=()->{longPress.remove(id);
    long now=android.os.SystemClock.uptimeMillis();
    if(now-due>LONG_PRESS_LATE&&waits<2){armLongPress(id,now+LONG_PRESS_LATE,waits+1);return;}
    if(handle!=0&&pointerHold(handle,id))performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS);};
   longPress.put(id,r);postDelayed(r,Math.max(0,due-android.os.SystemClock.uptimeMillis()));
  }
  private void cancelLongPress(int id){Runnable r=longPress.get(id);if(r!=null){removeCallbacks(r);longPress.remove(id);}}
  private void cancelAllLongPress(){for(int i=0;i<longPress.size();i++)removeCallbacks(longPress.valueAt(i));longPress.clear();}
  // Keyboard keys that are down: the core's source of each (0x10000 or 0x20000 + key code), what it pressed and when.
  private final android.util.SparseIntArray hostKeys=new android.util.SparseIntArray();
  private final android.util.SparseLongArray hostKeysAt=new android.util.SparseLongArray();
  // Per key code, the last release seen: when its press was made, and how long it was down.
  private final android.util.SparseArray<long[]> lifted=new android.util.SparseArray<>();
  /* Each key goes to the input method first, and what that leaves comes to onKeyDown and onKeyUp. A screen
     keyboard that is just opening hands the first key's press back after its release has gone by: the key stayed
     down. So the release is taken here, before the input method, which also covers one that keeps it. */
  @Override public boolean dispatchKeyEventPreIme(KeyEvent e){
   if(e.getAction()==KeyEvent.ACTION_UP){
    int code=e.getKeyCode();
    quiet.input(System.nanoTime());
    lifted.put(code,new long[]{e.getDownTime(),e.getEventTime()-e.getDownTime()});
    hostUp(0x10000+code);hostUp(0x20000+code);
   }
   return super.dispatchKeyEventPreIme(e);
  }
  /** A keyboard key's press, or its repeat. */
  void hostDown(KeyEvent e,int source,int key){
   long[] up=lifted.get(e.getKeyCode());
   boolean late=up!=null&&up[0]==e.getDownTime();   // it is up again already
   if(late&&e.getRepeatCount()>0)return;
   if(e.getRepeatCount()==0)hostUp(source);
   if(hostKeys.indexOfKey(source)<0){hostKeys.put(source,key);hostKeysAt.put(source,e.getDownTime());}
   inputTime(handle,e.getEventTime());
   keyIdentity(handle,source,hostKeys.get(source),true);
   if(late){
    long down=e.getDownTime();
    postDelayed(()->{if(hostKeysAt.get(source)==down)hostUp(source);},Math.max(1,up[1]));   // not a later press of it
   }
  }
  boolean hostUp(int source){
   int i=hostKeys.indexOfKey(source);
   if(i<0)return false;
   int key=hostKeys.valueAt(i);hostKeys.removeAt(i);
   if(handle!=0)keyIdentity(handle,source,key,false);
   return true;
  }
  /** The view no longer hears of the keyboard: what is down there goes up. */
  private void hostKeysUp(){while(hostKeys.size()>0)hostUp(hostKeys.keyAt(0));}
  @Override protected void onFocusChanged(boolean gain,int direction,android.graphics.Rect from){
   super.onFocusChanged(gain,direction,from);
   if(!gain&&hostKeys!=null)hostKeysUp();   // null: called from the constructor
  }
  @Override public boolean onKeyDown(int code,KeyEvent e){
   // The HP-75C's SHIFT and LOCK: Shift and Caps Lock on their own
   // (doc/native/hp75.md); models that do not map them keep the framework's.
   int modifier=code==KeyEvent.KEYCODE_SHIFT_LEFT||code==KeyEvent.KEYCODE_SHIFT_RIGHT?0x1300:
    code==KeyEvent.KEYCODE_CAPS_LOCK?0x1302:0;
   if(modifier!=0&&handle!=0&&hostKeyMapped(handle,modifier)){
    // Caps Lock is sent at its release, once the keyboard's own state has turned
    if(modifier==0x1300&&e.getRepeatCount()==0)hostDown(e,0x10000+code,modifier);
    return true;
   }
   // CTRL and Ctrl chords are handled in dispatchKeyEvent; chords never reach
   // the calculator (as on Web/Win32).
   if(isCtrl(code)||e.isCtrlPressed())return super.onKeyDown(code,e);
   // Tab is the KML gold shift on Android (Win32 alone uses Tab for hold-to-TURBO).
   int c=code>=KeyEvent.KEYCODE_F1&&code<=KeyEvent.KEYCODE_F12?0x1001+code-KeyEvent.KEYCODE_F1:code==KeyEvent.KEYCODE_TAB?9:code==KeyEvent.KEYCODE_ENTER?13:code==KeyEvent.KEYCODE_DEL?8:code==KeyEvent.KEYCODE_ESCAPE?27:e.getUnicodeChar();
   // The HP-75C's cursor and editing keys and Shift+F1 to F12, as Emu75 maps
   // them; models that do not map them keep the framework's handling.
   if(handle!=0){
    int extra=code==KeyEvent.KEYCODE_DPAD_LEFT?0x1102:code==KeyEvent.KEYCODE_DPAD_RIGHT?0x1103:
     code==KeyEvent.KEYCODE_DPAD_UP?0x1104:code==KeyEvent.KEYCODE_DPAD_DOWN?0x1105:
     code==KeyEvent.KEYCODE_MOVE_HOME?0x1106:code==KeyEvent.KEYCODE_MOVE_END?0x1107:
     code==KeyEvent.KEYCODE_PAGE_UP?0x1108:code==KeyEvent.KEYCODE_PAGE_DOWN?0x1100:
     code==KeyEvent.KEYCODE_INSERT?0x1109:code==KeyEvent.KEYCODE_FORWARD_DEL?127:
     e.isShiftPressed()&&code>=KeyEvent.KEYCODE_F1&&code<=KeyEvent.KEYCODE_F12?0x1201+code-KeyEvent.KEYCODE_F1:0;
    if(extra!=0&&hostKeyMapped(handle,extra))c=extra;
   }
   if(c!=0&&handle!=0){if(e.getRepeatCount()==0&&hostKeyMapped(handle,c))pausedNotice();hostDown(e,0x10000+code,c);return true;}
   return super.onKeyDown(code,e);
  }
  @Override public boolean onKeyUp(int code,KeyEvent e){
   if(code==KeyEvent.KEYCODE_CAPS_LOCK&&handle!=0&&hostKeyMapped(handle,0x1302)){
    int caps=e.isCapsLockOn()?0x1302:0x1303;
    keyIdentity(handle,0x10000+code,caps,true);
    keyIdentity(handle,0x10000+code,caps,false);
    return true;
   }
   if(hostUp(0x10000+code))return true;
   return super.onKeyUp(code,e);
  }
  @Override public void onWindowFocusChanged(boolean focus){
   super.onWindowFocusChanged(focus);
   if(!focus){dropKey();pendingSecond=-1;dropReleases();hostKeys.clear();if(handle!=0)releaseInput(handle);}
  }
 }
}
