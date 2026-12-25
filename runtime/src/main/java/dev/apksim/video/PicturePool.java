package dev.apksim.video;

import android.graphics.Bitmap;

/**
 * The pictures one producer publishes to a view, in rotation: one being filled, the one published, and the last two the
 * view recorded ({@link VideoSurfaces}). A new full-size Bitmap for each frame would outrun the garbage collector,
 * which does not count its pixels.
 */
public final class PicturePool {
  private static final int SIZE = 4;

  private final Bitmap[] pool = new Bitmap[SIZE + 1];
  private int place;

  /** A picture of this size that nobody reads. One still read, or of another size, is retired when its place is needed. */
  public synchronized Bitmap spare(int width, int height) {
    int slot = place;
    for (int i = 0; i < SIZE && pool[slot] != null && VideoSurfaces.inUse(pool[slot]); i++) slot = (slot + 1) % SIZE;
    place = (slot + 1) % SIZE;
    Bitmap old = pool[slot];
    if (old != null && old.getWidth() == width && old.getHeight() == height && !VideoSurfaces.inUse(old)) return old;
    pool[slot] = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
    if (old != null) VideoSurfaces.retire(old);
    return pool[slot];
  }

  /**
   * The same for a producer that has one picture more than the others at a time: [queued] (null: none), which waits for the
   * display while the next is filled. As few pictures as will do take turns: each is as large as the screen.
   */
  public synchronized Bitmap spare(int width, int height, Bitmap queued) {
    int free = -1;
    for (int i = 0; i < pool.length; i++) {
      Bitmap b = pool[i];
      if (b != null && (b == queued || VideoSurfaces.inUse(b))) continue;
      if (b != null && b.getWidth() == width && b.getHeight() == height) return b;
      if (free < 0 || b != null && pool[free] == null) free = i;  // one of another size goes first
    }
    if (free < 0) for (free = 0; pool[free] == queued; ) free++;  // all are read: as above
    Bitmap old = pool[free];
    pool[free] = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
    if (old != null) VideoSurfaces.retire(old);
    return pool[free];
  }

  /** Frees the pictures nobody reads, but for [queued] and [filling], which their producer has. */
  public synchronized void trim(Bitmap queued, Bitmap filling) {
    for (int i = 0; i < pool.length; i++) {
      Bitmap b = pool[i];
      if (b == null || b == queued || b == filling || VideoSurfaces.inUse(b)) continue;
      VideoSurfaces.retire(b);
      pool[i] = null;
    }
  }

  /** The producer is done: each picture goes with its last reader. */
  public void retire() {
    retire(null);
  }

  /** The same, but for [next], still to be published: the producer retires that one itself. */
  public synchronized void retire(Bitmap next) {
    for (int i = 0; i < pool.length; i++) {
      if (pool[i] != null && pool[i] != next) VideoSurfaces.retire(pool[i]);
      pool[i] = null;
    }
  }
}
