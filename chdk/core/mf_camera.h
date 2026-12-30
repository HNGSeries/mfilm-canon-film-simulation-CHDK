/* What M-Film has to know of the PowerShot it is built for (CHDK's makefiles say which: CAMERA_g15 ...),
 * for the core and for the film OS. What the build itself has to know is in cameras.py.
 *
 *   MF_MODEL       as its pictures have it (EXIF)
 *   MF_LENS        for the film OS's camera page
 *   MF_MP          megapixels of its RAW files
 *   MF_ISO_MIN     the least ISO it has
 *   MF_KIND        which looks it has, and which it starts with (fos_touch.h)
 *   MF_PALETTE     0: its screen has a layer of colours for us (DIGIC 6). Else 8 bits a pixel, in Canon's
 *                  palette: how a solid colour is marked in that (mf_screen8.inc)
 *   MF_PALETTES_FREE  a bit for each of Canon's palettes with numbers that Canon leaves free: those in which
 *                  CHDK puts its menus' colours (load_chdk_palette in its port), shooting and playback
 *   MF_TOUCH       M-Film can read its touch screen (mf_touch.c)
 *   MF_TP_CODE     it has one that M-Film can not read yet: where Canon's driver is, from 2 KB before
 *                  task_TouchPanel to TouchPanelStopPrintPosition_FW. It is there in all its firmwares
 *
 * The buttons: CHDK's name for the one that does it, and what is printed on the camera.
 *   MF_KEY_OPEN    opens M-Film. Is it needed there while Canon plays pictures (the trash button), then
 *                  MF_OPEN_REC_ONLY
 *   MF_KEY_INFO    the second button of every page
 *   MF_KEY_PLAY    the prints. MF_PLAY_CLOSED: it is Canon's PLAYBACK, which can show them while shooting, too */
#ifndef MF_CAMERA_H
#define MF_CAMERA_H

#define MF_PLAY_CLOSED      1
#define MF_OPEN_REC_ONLY    0
#define MF_FRAME_JPEG       0           /* 1: a frame is a JPEG, the camera writes no RAW */
#define FOS_KEY_PLAY        "PLAY"
#define MF_BORROW           0           /* 1: no EXMEM is kept, a block is borrowed while M-Film is open (mf_port.c) */
#define MF_TEST_LOG         0           /* 1: more in MFILM.LOG, and what may stop the camera is tried once (mf_try) */

#if defined(CAMERA_g7x)
#define MF_MODEL            "Canon PowerShot G7 X"
#define MF_LENS             "8.8-36.8 mm f/1.8-2.8"
#define MF_MP               20
#define MF_ISO_MIN          125
#define MF_KIND             CAMERA_KEYS
#define MF_TOUCH            0
#define MF_TP_CODE          0xFC0E1A22, 0xFC0E2792
#define MF_PALETTE          0
#define MF_KEY_OPEN         KEY_WIFI
#define FOS_KEY_TRASH       "WI-FI"
#define MF_KEY_INFO         KEY_ERASE           /* the same button as on the Mark II, as CHDK has it here */
#define FOS_KEY_INFO        "RING"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_g5x)
#define MF_MODEL            "Canon PowerShot G5 X"
#define MF_LENS             "8.8-36.8 mm f/1.8-2.8"
#define MF_MP               20
#define MF_ISO_MIN          125
#define MF_KIND             CAMERA_KEYS
#define MF_TOUCH            0
#define MF_TP_CODE          0xFC15E1C6, 0xFC15EF34
#define MF_PALETTE          0
#define MF_KEY_OPEN         KEY_WIFI
#define FOS_KEY_TRASH       "WI-FI"
#define MF_KEY_INFO         KEY_DISPLAY
#define FOS_KEY_INFO        "DISP"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_g16)
#define MF_MODEL            "Canon PowerShot G16"
#define MF_LENS             "6.1-30.5 mm f/1.8-2.8"
#define MF_MP               12
#define MF_ISO_MIN          80
#define MF_KIND             CAMERA_KEYS
#define MF_TOUCH            0
#define MF_PALETTE          0
#define MF_KEY_OPEN         KEY_PRINT
#define FOS_KEY_TRASH       "S"
#define MF_KEY_INFO         KEY_AE_LOCK
#define FOS_KEY_INFO        "*"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_g15)
#define MF_MODEL            "Canon PowerShot G15"
#define MF_LENS             "6.1-30.5 mm f/1.8-2.8"
#define MF_MP               12
#define MF_ISO_MIN          80
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x3F
#define MF_PALETTES_FREE    0x61
#define MF_KEY_OPEN         KEY_PRINT
#define FOS_KEY_TRASH       "S"
#define MF_KEY_INFO         KEY_AE_LOCK
#define FOS_KEY_INFO        "*"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_s110)
/* Every button it has is in use, so RING FUNC. does two things: it opens M-Film, and is the second button in it.
 * MENU leaves it. The screen feels fingers, but CHDK has no way to read them. */
#define MF_MODEL            "Canon PowerShot S110"
#define MF_LENS             "5.2-26.0 mm f/2-5.9"
#define MF_MP               12
#define MF_ISO_MIN          80
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x3F
#define MF_PALETTES_FREE    0x61
#define MF_KEY_OPEN         KEY_ERASE
#undef  MF_OPEN_REC_ONLY
#define MF_OPEN_REC_ONLY    1
#define FOS_KEY_TRASH       "RING"
#define MF_KEY_INFO         KEY_ERASE
#define FOS_KEY_INFO        "RING"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_g1x)
#define MF_MODEL            "Canon PowerShot G1 X"
#define MF_LENS             "15.1-60.4 mm f/2.8-5.8"
#define MF_MP               14
#define MF_ISO_MIN          100
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x03
#define MF_PALETTES_FREE    0x49
#define MF_KEY_OPEN         KEY_PRINT
#define FOS_KEY_TRASH       "S"
#define MF_KEY_INFO         KEY_AE_LOCK
#define FOS_KEY_INFO        "*"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_sx50hs)
#define MF_MODEL            "Canon PowerShot SX50 HS"
#define MF_LENS             "4.3-215 mm f/3.4-6.5"
#define MF_MP               12
#define MF_ISO_MIN          80
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x3F
#define MF_PALETTES_FREE    0x61
#define MF_KEY_OPEN         KEY_PRINT
#define FOS_KEY_TRASH       "S"
#define MF_KEY_INFO         KEY_DISPLAY
#define FOS_KEY_INFO        "DISP"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_g12)
/* CHDK cannot read PLAYBACK here: it is always Canon's, and * shows the prints */
#define MF_MODEL            "Canon PowerShot G12"
#define MF_LENS             "6.1-30.5 mm f/2.8-4.5"
#define MF_MP               10
#define MF_ISO_MIN          80
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x03
#define MF_PALETTES_FREE    0x51
#define MF_KEY_OPEN         KEY_PRINT
#define FOS_KEY_TRASH       "S"
#define MF_KEY_INFO         KEY_DISPLAY
#define FOS_KEY_INFO        "DISP"
#define MF_KEY_PLAY         KEY_AE_LOCK
#undef  FOS_KEY_PLAY
#define FOS_KEY_PLAY        "*"
#undef  MF_PLAY_CLOSED
#define MF_PLAY_CLOSED      0

#elif defined(CAMERA_s95)
#define MF_MODEL            "Canon PowerShot S95"
#define MF_LENS             "6.0-22.5 mm f/2-4.9"
#define MF_MP               10
#define MF_ISO_MIN          80
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x03
#define MF_PALETTES_FREE    0
#define MF_KEY_OPEN         KEY_PRINT
#define FOS_KEY_TRASH       "S"
#define MF_KEY_INFO         KEY_DISPLAY
#define FOS_KEY_INFO        "DISP"
#define MF_KEY_PLAY         KEY_PLAYBACK

#elif defined(CAMERA_ixus185_elph185)
/* The IXUS 185 (ELPH 185) writes no RAW: a frame is its JPEG (MF_FRAME_JPEG, fos_jsrc.inc). It has no DISP
 * button and no S, and the movie button is always Canon's: Auto Zoom opens M-Film and is the second button in it, as
 * RING FUNC. is on the S110; MENU leaves it. Canon's screen is 720 x 360 bytes, of which CHDK and M-Film draw
 * on 240 rows, as on the S95. */
#define MF_MODEL            "Canon IXUS 185"
#define MF_LENS             "5.0-40.0 mm f/3.2-6.9"
#define MF_MP               20
#define MF_ISO_MIN          100
#define MF_KIND             CAMERA_LOW_RAM
#define MF_TOUCH            0
#define MF_PALETTE          0x03
#define MF_PALETTES_FREE    0
#define MF_PALETTE_CANON    1           /* its own colours cannot be loaded; MF_PALETTE is a guess (mf_screen8.inc) */
#undef  MF_FRAME_JPEG
#define MF_FRAME_JPEG       1
#define MF_KEY_OPEN         KEY_ERASE           /* "auto zoom", bottom left. Canon's erase is UP */
#define FOS_BIGUI                       /* 320 x 240 points on 2.7 inches, as the EOS 1100D has: larger letters */
#define FOS_JSRC 1                      /* the film OS develops JPEGs, and its texts say so */
#undef  MF_BORROW
#define MF_BORROW           1
#undef  MF_TEST_LOG
#define MF_TEST_LOG         1
#define FOS_KEY_TRASH       "A.ZOOM"
#define MF_KEY_INFO         KEY_ERASE
#define FOS_KEY_INFO        "A.ZOOM"
#define MF_KEY_PLAY         KEY_PLAYBACK

#else   /* CAMERA_g7x2 */
#define MF_MODEL            "Canon PowerShot G7 X Mark II"
#define MF_LENS             "8.8-36.8 mm f/1.8-2.8"
#define MF_MP               20
#define MF_ISO_MIN          125
#define MF_KIND             CAMERA_TOUCH
#define MF_TOUCH            1
#define MF_PALETTE          0
#define MF_KEY_OPEN         KEY_WIFI
#define FOS_KEY_TRASH       "WI-FI"
#define MF_KEY_INFO         KEY_DISPLAY         /* RING FUNC. */
#define FOS_KEY_INFO        "RING"
#define MF_KEY_PLAY         KEY_PLAYBACK
#endif

/* The darkroom's bigger prints: a third and a half of the sensor each way, the middle of a 4:3 one */
#if MF_MP == 20
#define MF_PRINT_M          "1824 " T_TIMES " 1216"
#define MF_PRINT_L          "2736 " T_TIMES " 1824"
#elif MF_MP == 14
#define MF_PRINT_M          "1450 " T_TIMES " 967"
#define MF_PRINT_L          "2176 " T_TIMES " 1450"
#elif MF_MP == 12
#define MF_PRINT_M          "1333 " T_TIMES " 888"
#define MF_PRINT_L          "2000 " T_TIMES " 1333"
#else
#define MF_PRINT_M          "1216 " T_TIMES " 810"
#define MF_PRINT_L          "1824 " T_TIMES " 1216"
#endif

/* How long a frame takes in the darkroom, ms, until one has been timed. The G7 X Mark II's small print was timed:
 * 15 s. The others are guesses, by the megapixels to read (twice for a bigger print); DIGIC 4 is slower. */
#define MF_MS(fixed, per_mp) (((fixed) + (per_mp) * MF_MP) * (MF_MP == 10 ? 13 : 10) / 10)
#define MF_MS_S             MF_MS(5000, 500)
#define MF_MS_M             MF_MS(10000, 1600)
#define MF_MS_L             MF_MS(15000, 2750)

#endif /* MF_CAMERA_H */
