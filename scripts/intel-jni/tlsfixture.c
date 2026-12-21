// Each worker must get the initial value and keep its own state on a second call.
#include <jni.h>
static __thread volatile int value = 17;

JNIEXPORT jint JNICALL Java_dev_apksim_intelcheck_MainActivity_addLocal(JNIEnv *env, jclass cls, jint delta) {
  value += delta;
  return value;
}
