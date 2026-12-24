/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileNotFoundException;

/** Serves the one image Copy display as image puts on the clipboard:
 * cache/clipboard/display.png, read-only. Android shares
 *  clipboard images as content URIs; the provider is not exported, and the
 *  clipboard grants a reading app access to this URI only. */
public final class ClipboardImageProvider extends ContentProvider {
 static final String AUTHORITY="org.nonpareil.plus.clipboard";
 static final String NAME="display.png";
 static final Uri URI=Uri.parse("content://"+AUTHORITY+"/"+NAME);
 static File file(android.content.Context context){return new File(new File(context.getCacheDir(),"clipboard"),NAME);}
 private File served(Uri uri)throws FileNotFoundException{
  if(!NAME.equals(uri.getLastPathSegment()))throw new FileNotFoundException(String.valueOf(uri));
  File f=file(getContext());if(!f.isFile())throw new FileNotFoundException(f.getPath());return f;
 }
 @Override public boolean onCreate(){return true;}
 @Override public String getType(Uri uri){return NAME.equals(uri.getLastPathSegment())?"image/png":null;}
 @Override public ParcelFileDescriptor openFile(Uri uri,String mode)throws FileNotFoundException{
  if(!"r".equals(mode))throw new FileNotFoundException("read-only");
  return ParcelFileDescriptor.open(served(uri),ParcelFileDescriptor.MODE_READ_ONLY);
 }
 @Override public Cursor query(Uri uri,String[] projection,String selection,String[] args,String order){
  File f;try{f=served(uri);}catch(FileNotFoundException ex){return null;}
  MatrixCursor c=new MatrixCursor(new String[]{OpenableColumns.DISPLAY_NAME,OpenableColumns.SIZE});
  c.addRow(new Object[]{NAME,f.length()});return c;
 }
 @Override public Uri insert(Uri uri,ContentValues values){throw new UnsupportedOperationException();}
 @Override public int delete(Uri uri,String selection,String[] args){throw new UnsupportedOperationException();}
 @Override public int update(Uri uri,ContentValues values,String selection,String[] args){throw new UnsupportedOperationException();}
}
