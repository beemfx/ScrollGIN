/* img_config.h - Works out which optional formats can be built.

	A format is enabled when the header of the library it needs can be found
	on the include path, so no compiler defines are required.  Defining one of
	the IMG_HAS_ values as 0 or 1 overrides the detection.

	BMP and TGA need no libraries and are always available. */
#ifndef __IMG_CONFIG_H__
#define __IMG_CONFIG_H__

/* __has_include can't be tested in the same #if that uses it. */
#if defined(__has_include)

#ifndef IMG_HAS_PNG
#if __has_include(<png.h>)
#define IMG_HAS_PNG 1
#else
#define IMG_HAS_PNG 0
#endif
#endif

#ifndef IMG_HAS_GIF
#if __has_include(<gif_lib.h>)
#define IMG_HAS_GIF 1
#else
#define IMG_HAS_GIF 0
#endif
#endif

#ifndef IMG_HAS_JPG
#if __has_include(<jpeglib.h>)
#define IMG_HAS_JPG 1
#else
#define IMG_HAS_JPG 0
#endif
#endif

#else /* Without __has_include assume every library is present. */

#ifndef IMG_HAS_PNG
#define IMG_HAS_PNG 1
#endif
#ifndef IMG_HAS_GIF
#define IMG_HAS_GIF 1
#endif
#ifndef IMG_HAS_JPG
#define IMG_HAS_JPG 1
#endif

#endif

#endif /* __IMG_CONFIG_H__ */
