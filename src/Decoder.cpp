/**  @file Decoder.cpp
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
#ifndef _TRANSAM_DECODER_CPP_
#define _TRANSAM_DECODER_CPP_

#include "Decoder.h"

#include "util/StringUtils.h"
#include "util/FileUtils.h"
#include "util/CmdBuffer.h"
using namespace tcanetpp;


namespace transam {


//-------------------------------------------------------------------------

Decoder::Decoder()
    : _notags(false),
      _dryrun(false),
      _clobber(false),
      _raw(false),
      _ffmpeg(true),
      _debug(false)
{}

Decoder::~Decoder() {}

//-------------------------------------------------------------------------

bool
Decoder::decode ( const TransFile & infile, TransFile & outfile )
{
    std::string cmd;

    if ( FileUtils::IsReadable(outfile.getFileName()) && ! this->clobber() )
    {
        _errstr = "Decode target output file already exists, set --clobber option to overwrite.";
        return false;
    }

    cmd = this->getDecoderExec(infile, outfile.getFileName());

    if ( cmd.empty() ) {
        _errstr = "Decoder has no exec for file " + infile.getFileName();
        return false;
    }

    std::cout << "Decode exec: `" << cmd << "'" << std::endl;

    if ( this->_dryrun )
        return true;

    CmdBuffer  cmdbuf;

    if ( ! cmdbuf.open(cmd) ) {
        _errstr = "Decoder error in command";
        return false;
    }

    StringBuffer  lines;
    StringBuffer::iterator sIter;

    cmdbuf.getAllLines(lines);

    for ( sIter = lines.begin(); sIter != lines.end(); ++sIter )
        std::cout << " '" << *sIter << std::endl;

    int status = cmdbuf.close();
    if ( status != 0 ) {
        _errstr = "Decoder::decode() decoder command exited with non-zero status";
        return false;
    }

    if ( ! this->notags() )
        outfile.setTags(infile.getTags());

    return true;
}

//-------------------------------------------------------------------------

bool
Decoder::decodePath ( TransFileList & wavs, const std::string & path,
                     const std::string & outpath )
{
    TransFileList  files;
    TransFileList::iterator  fIter;

    if ( ! TransFile::ReadPath(path, files, false, _notags) ) {
        _errstr = "decodePath() failed to read files from path: " + path;
        return false;
    }

    for ( fIter = files.begin(); fIter != files.end(); ++fIter )
    {
        TransFile & intf    = (TransFile&) *fIter;
        std::string outfile = this->getOutputName(intf.getFileName(), outpath);

        if ( intf.type() < AUDIO_MP3 )
        {
            std::cout << "Decode::decodePath() input file " << intf.getFileName()
                      << " is already a wav/pcm file." << std::endl;
            wavs.push_back(intf);
        }
        else
        {
            if ( ! this->notags() )
            {
                if ( intf.type() != AUDIO_SHN && ! intf.readTags() )
                    std::cout << "decodePath() ERROR reading metadata tags: "
                              << intf.getFileName() << std::endl;
            }

            if ( outfile.empty() ) {
                _errstr = "decodePath() ERROR generating output filename.";
                return false;
            }

            if ( _debug )
                std::cout << "\noutfile: " << outfile << std::endl;

            TransFile outtf(outfile, this->raw() ? AUDIO_RAW : AUDIO_WAV);

            if ( this->decode(intf, outtf) ) {
                wavs.push_back(outtf);
            } else {
                return false;
            }
        }
    }

    if ( this->_debug )
        std::cout << "Decoding finished.\n" << std::endl;

    files.clear();

    return true;
}

//-------------------------------------------------------------------------

void
Decoder::dryrun ( bool dryrun )
{
    _dryrun = dryrun;
}

bool
Decoder::dryrun() const
{
    return _dryrun;
}

//-------------------------------------------------------------------------

void
Decoder::debug ( bool debug )
{
    _debug = debug;
}

bool
Decoder::debug() const
{
    return _debug;
}

//-------------------------------------------------------------------------

void
Decoder::notags ( bool notags )
{
    _notags = notags;
}

bool
Decoder::notags() const
{
    return _notags;
}

//-------------------------------------------------------------------------

void
Decoder::clobber ( bool clobber )
{
    _clobber = clobber;
}

bool
Decoder::clobber() const
{
    return _clobber;
}

//-------------------------------------------------------------------------

void
Decoder::ffmpeg ( bool f )
{
    _ffmpeg = f;
}

bool
Decoder::ffmpeg() const
{
    return _ffmpeg;
}

//-------------------------------------------------------------------------

void
Decoder::raw ( bool raw )
{
    _raw = raw;
}

bool
Decoder::raw() const
{
    return _raw;
}

//-------------------------------------------------------------------------

std::string
Decoder::getDecoderExec ( const TransFile & infile, const std::string & outfile )
{
    std::string  cmd;
    encoding_t   type = infile.getType();

    if ( type == AUDIO_AAC && ! this->ffmpeg() )
        type = AUDIO_MP4;
    else if ( type == AUDIO_MP4 && this->ffmpeg() )
        type = AUDIO_AAC;

    std::string  qin  = ShellQuote(infile.getFileName());
    std::string  qout = ShellQuote(outfile);

    switch ( type )
    {
        case AUDIO_MP3:
            cmd = MP3_DECODER;
            if ( this->raw() )
                cmd.append(MP3D_RAW);
            else
                cmd.append(MP3D_OPTS);
            cmd.append(qin).append(" ").append(qout);
            break;
        case AUDIO_MP4:
            cmd = MP4_DECODER;
            cmd.append(MP4_IF).append(qin);
            cmd.append(MP4_OF).append(qout);
            break;
        case AUDIO_AAC:
            cmd = AAC_DECODER;
            cmd.append(AAC_NOSTDIN);
            cmd.append(this->clobber() ? AAC_FORCE : AAC_NOFORCE);
            cmd.append(AAC_IF).append(qin);
            if ( this->raw() )
                cmd.append(AAC_RAW);
            else
                cmd.append(" ");
            cmd.append(qout);
            break;
        case AUDIO_FLAC:
            cmd = FLAC_DECODER;
            if ( this->clobber() )
                cmd.append(FLACD_FORCE);
            if ( this->raw() )
                cmd.append(FLACD_RAW);
            cmd.append(FLACD_OPTS).append(qout);
            cmd.append(" ").append(qin);
            break;
        case AUDIO_OGG:
            cmd = OGG_DECODER;
            if ( this->raw() )
                cmd.append(OGGD_RAW);
            cmd.append(OGGD_OPTS).append(qout);
            cmd.append(" ").append(qin);
            break;
        case AUDIO_SHN:
            cmd = SHN_DECODER;
            if ( this->raw() )
                cmd.append(SHN_RAW);
            cmd.append(SHN_OPTS);
            cmd.append(qin).append(" ").append(qout);
            break;
        case AUDIO_UNK:
        case AUDIO_WAV:  // TODO: Allow WAV to RAW
        case AUDIO_RAW:
            std::cout << "Decoder::getDecoderExec() Skipping raw/pcm/wav file" << std::endl;
            break;
        default:
            std::cout << "Decoder::getDecoderExec() Unsupported format." << std::endl;
            break;
    }

    return cmd;
}

//-------------------------------------------------------------------------

std::string
Decoder::getOutputName ( const std::string & infile, const std::string & outpath )
{
    std::string  outf;
    int  indx;

    indx = StringUtils::LastIndexOf(infile, ".");
    outf = (indx >= 0) ? infile.substr(0, indx) : infile;

    if ( this->raw() )
        outf.append(".pcm");
    else
        outf.append(".wav");

    if ( ! outpath.empty() )
    {
        indx = StringUtils::LastIndexOf(outf, "/");
        if ( indx >= 0 )
            outf = outf.substr(indx+1);
        outf = outpath + "/" + outf;
    }

    return outf;
}

//-------------------------------------------------------------------------

std::string&
Decoder::getErrorStr()
{
    return _errstr;
}

//-------------------------------------------------------------------------

}  // namespace

#endif  // _TRANSAM_DECODE_CPP_