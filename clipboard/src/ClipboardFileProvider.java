package com.britzl.defold.clipboard;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;

public class ClipboardFileProvider extends ContentProvider {
	private static final String DIR_NAME = "clipboard";
	private static final String FILE_NAME = "clipboard.png";

	public static File getClipboardFile(Context context) {
		File dir = new File(context.getCacheDir(), DIR_NAME);
		if (!dir.exists()) {
			dir.mkdirs();
		}
		return new File(dir, FILE_NAME);
	}

	public static Uri getUri(Context context) {
		return Uri.parse("content://" + context.getPackageName() + ".clipboard.fileprovider/" + FILE_NAME);
	}

	@Override
	public boolean onCreate() {
		return true;
	}

	@Override
	public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
		File file = getClipboardFile(getContext());
		String[] columns = (projection != null && projection.length > 0)
				? projection
				: new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE };

		MatrixCursor cursor = new MatrixCursor(columns, 1);
		Object[] row = new Object[columns.length];
		for (int i = 0; i < columns.length; i++) {
			if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) {
				row[i] = FILE_NAME;
			}
			else if (OpenableColumns.SIZE.equals(columns[i])) {
				row[i] = Long.valueOf(file.length());
			}
			else {
				row[i] = null;
			}
		}
		cursor.addRow(row);
		return cursor;
	}

	@Override
	public String getType(Uri uri) {
		return "image/png";
	}

	@Override
	public Uri insert(Uri uri, ContentValues values) {
		throw new UnsupportedOperationException("Not supported");
	}

	@Override
	public int delete(Uri uri, String selection, String[] selectionArgs) {
		return 0;
	}

	@Override
	public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
		return 0;
	}

	@Override
	public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
		File file = getClipboardFile(getContext());
		int flags = ParcelFileDescriptor.MODE_READ_ONLY;
		if (mode != null && mode.contains("w")) {
			flags = ParcelFileDescriptor.MODE_WRITE_ONLY
					| ParcelFileDescriptor.MODE_CREATE
					| ParcelFileDescriptor.MODE_TRUNCATE;
		}
		return ParcelFileDescriptor.open(file, flags);
	}
}
