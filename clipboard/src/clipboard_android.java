package com.britzl.defold.clipboard;


import android.util.Log;
import android.app.Activity;
import android.content.Context;
import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.ContentResolver;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.lang.Runnable;
import java.nio.ByteBuffer;
import java.util.concurrent.FutureTask;
import java.util.concurrent.Callable;
import java.lang.Exception;

class ClipboardExtension {
	private static final String TAG = "clipboard";

	public static void ToClipboard(final Activity activity, final String text) {
		// must run on UI thread or getSystemService() will not return (and there's no crash either)
		activity.runOnUiThread(new Runnable() {
			@Override
			public void run() {
				if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.HONEYCOMB) {
					android.content.ClipboardManager clipboard = (android.content.ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
					ClipData clip = ClipData.newPlainText("Simple text", text);
					clipboard.setPrimaryClip(clip);
				}
				else {
					android.text.ClipboardManager clipboard = (android.text.ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
					clipboard.setText(text);
				}
			}
		});
	}

	public static String FromClipboard(final Activity activity) {
		FutureTask<String> futureResult = new FutureTask<String>(new Callable<String>() {
			@Override
			public String call() throws Exception {
				String text = "";
				if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.HONEYCOMB) {
					android.content.ClipboardManager clipboard = (android.content.ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
					if (clipboard.hasPrimaryClip() && clipboard.getPrimaryClipDescription().hasMimeType(android.content.ClipDescription.MIMETYPE_TEXT_PLAIN)) {
						ClipData.Item item = clipboard.getPrimaryClip().getItemAt(0);
						text = item.getText().toString();
						if(text == null) {
							text = "";
						}
					}
				}
				else {
					android.text.ClipboardManager clipboard = (android.text.ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
					text = clipboard.getText().toString();
				}
				return text;
			}
		});

		activity.runOnUiThread(futureResult);
		try {
			return futureResult.get();
		}
		catch(Exception e) {
			Log.w(TAG, "Unable to get text from clipboard");
			return "";
		}
	}

	public static boolean HasImage(final Activity activity) {
		FutureTask<Boolean> futureResult = new FutureTask<Boolean>(new Callable<Boolean>() {
			@Override
			public Boolean call() throws Exception {
				ClipboardManager clipboard = getClipboard(activity);
				if (clipboard == null || !clipboard.hasPrimaryClip()) {
					return Boolean.FALSE;
				}
				return Boolean.valueOf(isImageClip(activity, clipboard));
			}
		});

		Boolean result = runOnUiThread(activity, futureResult, Boolean.FALSE);
		return result != null && result.booleanValue();
	}

	public static byte[] FromClipboardImage(final Activity activity) {
		FutureTask<byte[]> futureResult = new FutureTask<byte[]>(new Callable<byte[]>() {
			@Override
			public byte[] call() throws Exception {
				ClipboardManager clipboard = getClipboard(activity);
				if (clipboard == null || !clipboard.hasPrimaryClip()) {
					return null;
				}
				ClipData clip = clipboard.getPrimaryClip();
				if (clip == null || clip.getItemCount() == 0) {
					return null;
				}
				Uri uri = clip.getItemAt(0).getUri();
				if (uri == null) {
					return null;
				}

				ContentResolver resolver = activity.getContentResolver();
				InputStream stream = null;
				Bitmap bitmap = null;
				try {
					stream = resolver.openInputStream(uri);
					if (stream == null) {
						return null;
					}
					BitmapFactory.Options options = new BitmapFactory.Options();
					options.inPreferredConfig = Bitmap.Config.ARGB_8888;
					options.inScaled = false;
					bitmap = BitmapFactory.decodeStream(stream, null, options);
				}
				catch (Exception e) {
					Log.w(TAG, "Unable to read image from clipboard", e);
					return null;
				}
				finally {
					closeQuietly(stream);
				}
				if (bitmap == null) {
					return null;
				}

				int width = bitmap.getWidth();
				int height = bitmap.getHeight();
				long pixelCount = (long)width * (long)height;
				if (width <= 0 || height <= 0 || pixelCount > (Integer.MAX_VALUE - 8) / 4) {
					bitmap.recycle();
					return null;
				}

				int[] argb = new int[(int)pixelCount];
				bitmap.getPixels(argb, 0, width, 0, 0, width, height);
				bitmap.recycle();

				// Header with dimensions followed by premultiplied RGBA8 pixels.
				ByteBuffer buffer = ByteBuffer.allocate(8 + (int)pixelCount * 4);
				buffer.putInt(width);
				buffer.putInt(height);
				for (int i = 0; i < argb.length; i++) {
					int color = argb[i];
					int a = (color >>> 24) & 0xff;
					int r = (color >> 16) & 0xff;
					int g = (color >> 8) & 0xff;
					int b = color & 0xff;
					// getPixels() returns non-premultiplied ARGB. The extension uses premultiplied RGBA.
					buffer.put((byte)((r * a + 127) / 255));
					buffer.put((byte)((g * a + 127) / 255));
					buffer.put((byte)((b * a + 127) / 255));
					buffer.put((byte)a);
				}
				return buffer.array();
			}
		});

		return runOnUiThread(activity, futureResult, null);
	}

	public static void ToClipboardImage(final Activity activity, final byte[] rgba, final int width, final int height) {
		activity.runOnUiThread(new Runnable() {
			@Override
			public void run() {
				if (rgba == null || width <= 0 || height <= 0) {
					return;
				}
				long pixelCount = (long)width * (long)height;
				if (pixelCount * 4 != rgba.length) {
					Log.w(TAG, "Invalid image data for clipboard");
					return;
				}

				int[] argb = new int[(int)pixelCount];
				for (int i = 0; i < argb.length; i++) {
					int a = rgba[i * 4 + 3] & 0xff;
					int r = rgba[i * 4] & 0xff;
					int g = rgba[i * 4 + 1] & 0xff;
					int b = rgba[i * 4 + 2] & 0xff;
					if (a == 0) {
						r = g = b = 0;
					}
					else if (a != 255) {
						r = Math.min(255, (r * 255 + a / 2) / a);
						g = Math.min(255, (g * 255 + a / 2) / a);
						b = Math.min(255, (b * 255 + a / 2) / a);
					}
					argb[i] = (a << 24) | (r << 16) | (g << 8) | b;
				}

				Bitmap bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
				bitmap.setPixels(argb, 0, width, 0, 0, width, height);

				File file = ClipboardFileProvider.getClipboardFile(activity);
				FileOutputStream out = null;
				try {
					out = new FileOutputStream(file);
					if (!bitmap.compress(Bitmap.CompressFormat.PNG, 100, out)) {
						Log.w(TAG, "Unable to encode image for clipboard");
						return;
					}
				}
				catch (Exception e) {
					Log.w(TAG, "Unable to write image for clipboard", e);
					return;
				}
				finally {
					closeQuietly(out);
					bitmap.recycle();
				}

				ClipboardManager clipboard = getClipboard(activity);
				if (clipboard == null) {
					return;
				}
				Uri uri = ClipboardFileProvider.getUri(activity);
				ClipData clip = ClipData.newUri(activity.getContentResolver(), "image", uri);
				clipboard.setPrimaryClip(clip);
			}
		});
	}

	private static ClipboardManager getClipboard(Activity activity) {
		return (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
	}

	private static boolean isImageClip(Activity activity, ClipboardManager clipboard) {
		ClipDescription description = clipboard.getPrimaryClipDescription();
		if (description != null) {
			for (int i = 0; i < description.getMimeTypeCount(); i++) {
				String mime = description.getMimeType(i);
				if (mime != null && mime.startsWith("image/")) {
					return true;
				}
			}
		}

		ClipData clip = clipboard.getPrimaryClip();
		if (clip != null) {
			for (int i = 0; i < clip.getItemCount(); i++) {
				Uri uri = clip.getItemAt(i).getUri();
				if (uri == null) {
					continue;
				}
				try {
					String mime = activity.getContentResolver().getType(uri);
					if (mime != null && mime.startsWith("image/")) {
						return true;
					}
				}
				catch (Exception e) {
					Log.w(TAG, "Unable to inspect clipboard image", e);
				}
			}
		}
		return false;
	}

	private static <T> T runOnUiThread(Activity activity, FutureTask<T> task, T fallback) {
		activity.runOnUiThread(task);
		try {
			return task.get();
		}
		catch (Exception e) {
			Log.w(TAG, "Clipboard operation failed", e);
			return fallback;
		}
	}

	private static void closeQuietly(InputStream stream) {
		if (stream != null) {
			try {
				stream.close();
			}
			catch (Exception e) {
			}
		}
	}

	private static void closeQuietly(OutputStream stream) {
		if (stream != null) {
			try {
				stream.close();
			}
			catch (Exception e) {
			}
		}
	}
}
