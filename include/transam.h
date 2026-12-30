/**
  * @file  transam.h
  *
  * TransAM -  Transcoding for Audio Media
  *
  * Allows for single-step transcoding from one audio format to another
  * such as flac->mp3 or flac->mp4 while keeping metadata intact.
  *
  * Copyright (c) 2010-2026 Timothy Charlton Arland <tcarland@gmail.com>
  *
  * This file is part of TransAM.
  *
  * TransAM is free software: you can redistribute it and/or modify
  * it under the terms of the GNU General Public License as published by
  * the Free Software Foundation, either version 3 of the License, or
  * (at your option) any later version.
  *
  * TransAM is distributed in the hope that it will be useful,
  * but WITHOUT ANY WARRANTY; without even the implied warranty of
  * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  * GNU General Public License for more details.
  *
  * You should have received a copy of the GNU General Public License
  * along with TransAM.  If not, see <https://www.gnu.org/licenses/>.
  *
 **/
#ifndef _TRANSAM_TRANSAM_H_
#define _TRANSAM_TRANSAM_H_

#include <inttypes.h>
#include <string>
#include <map>


namespace transam {

#define TRANSAM_VERSION  "v26.12.30"
#define TRANSAM_LICENSE  "Copyright (c)2010-2026 Timothy C. Arland <tcarland@gmail.com>"

#define TRANSAM_DEFAULT_BITRATE 256


// supported encoding types
typedef enum encoding_types {
    AUDIO_UNK     = 0, // unknown|unsupported
    AUDIO_RAW     = 1, // raw|pcm
    AUDIO_WAV     = 2, // wav
    AUDIO_MP3     = 3, // lame
    AUDIO_MP4     = 4, // nero
    AUDIO_AAC     = 5, // ffmpeg
    AUDIO_FLAC    = 6, // flac
    AUDIO_OGG     = 7, // vorbis
    AUDIO_SHN     = 8  // shorten
} encoding_t;

typedef encoding_t enc_t;


// Command and options for each encoding type
// LAME is the preferred mp3 encoder/decoder
inline const std::string  MP3_ENCODER  = "lame";
inline const std::string  MP3_DECODER  = "lame";
inline const std::string  MP3E_OPTS    = " -h -b ";
inline const std::string  MP3D_OPTS    = " --decode ";
inline const std::string  MP3D_RAW     = " --decode -t ";

// neroAacEnc does not support encoding raw pcm
inline const std::string  MP4_ENCODER  = "neroAacEnc";
inline const std::string  MP4_DECODER  = "neroAacDec";
inline const std::string  MP4E_OPTS    = " -br ";
inline const std::string  MP4_IF       = " -if ";
inline const std::string  MP4_OF       = " -of ";

// consider switching to ffmpeg as libfaac improves.
// ffmpeg [options] [[infile options] -i infile]... {[outfile options] outfile}...
inline const std::string  AAC_ENCODER  = "ffmpeg";
inline const std::string  AAC_DECODER  = "ffmpeg";
inline const std::string  AAC_NOSTDIN  = " -nostdin";
inline const std::string  AAC_FORCE    = " -y";
inline const std::string  AAC_NOFORCE  = " -n";
inline const std::string  AAC_FDKOPTS  = " -c:a libfdk_aac "; // fraunhaufer lib
inline const std::string  AAC_AACOPTS  = " -c:a aac ";
inline const std::string  AAC_CBR      = "-b:a 128k ";
inline const std::string  AAC_VBR      = "-vbr 5 ";
inline const std::string  AAC_IF       = " -i ";
inline const std::string  AAC_FORMAT   = "-f adts";  // AAC-LE
inline const std::string  AAC_RAW      = " -f s16le ";

// FLAC
inline const std::string  FLAC_ENCODER = "flac";
inline const std::string  FLAC_DECODER = "flac";
inline const std::string  FLACD_OPTS   = " -d --output-name=";
inline const std::string  FLACD_RAW    = " --force-raw-format --endian=little --sign=signed";
inline const std::string  FLACD_FORCE  = " -f";
inline const std::string  FLACE_OPTS   = " -8 -V -f -o ";
inline const std::string  FLACE_1648   = " --endian=little --sign=signed --channels=2 --bps=16 --sample-rate=48000";
inline const std::string  FLACE_2496   = " --endian=little --sign=signed --channels=2 --bps=24 --sample-rate=96000";

inline const std::string  OGG_ENCODER  = "oggenc";
inline const std::string  OGG_DECODER  = "oggdec";
inline const std::string  OGGE_OPTS    = " -b ";
inline const std::string  OGGE_OUT     = " -o ";
inline const std::string  OGGD_OPTS    = " --output=";
inline const std::string  OGGD_RAW     = " --bits=16 --raw ";

inline const std::string  SHN_DECODER  = "shorten";
inline const std::string  SHN_OPTS     = " -x ";
inline const std::string  SHN_RAW      = " -t s16";


/** Safely single-quotes an argument for POSIX /bin/sh command execution.
  * Prevents command injection via shell metacharacters ($, `, ", \, ;, etc.).
 **/
inline std::string
ShellQuote ( const std::string & arg )
{
    std::string quoted = "'";

    for ( char c : arg )
    {
        if ( c == '\'' )
            quoted.append("'\\''");
        else if ( c != '\0' )
            quoted.push_back(c);
    }

    quoted.push_back('\'');
    return quoted;
}

} // namespace

#endif // _TRANSAM_TRANSAM_H_
