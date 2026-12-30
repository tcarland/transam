/** @file transam_test.cpp
  *
  * Unit and integration tests for TransAM (TransFile, Encoder, Decoder).
  * Generates synthetic WAV audio fixtures using sox or ffmpeg (whichever
  * is available on the test system) to exercise encoding and decoding paths.
  *
 **/
#define _TRANSAM_TEST_CPP_

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "transam.h"
#include "TransFile.h"
#include "Encoder.h"
#include "Decoder.h"
using namespace transam;

#include "util/CmdBuffer.h"
using namespace tcanetpp;

namespace fs = std::filesystem;


static int g_passed  = 0;
static int g_failed  = 0;
static int g_skipped = 0;

#define CHECK(expr)                                                            \
    do {                                                                       \
        if ( ! (expr) ) {                                                      \
            std::cerr << "  [FAIL] " << __FILE__ << ":" << __LINE__            \
                      << " expression failed: " #expr << std::endl;            \
            ++g_failed;                                                        \
            return false;                                                      \
        }                                                                      \
    } while ( 0 )

#define RUN_TEST(fn)                                                           \
    do {                                                                       \
        std::cout << "[TEST] " #fn << std::endl;                               \
        if ( fn() ) {                                                          \
            std::cout << "  [PASS] " #fn << std::endl;                         \
            ++g_passed;                                                        \
        }                                                                      \
    } while ( 0 )


// -------------------------------------------------------------------------
// Helpers
// -------------------------------------------------------------------------

class TempDir {
  public:
    explicit TempDir ( const std::string & prefix )
    {
        std::string tmpl = (fs::temp_directory_path() / (prefix + "_XXXXXX")).string();
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        char * created = ::mkdtemp(buf.data());
        if ( created != nullptr )
            _path = created;
    }

    ~TempDir()
    {
        if ( ! _path.empty() ) {
            std::error_code ec;
            fs::remove_all(_path, ec);
        }
    }

    const std::string& path() const { return _path; }
    std::string join ( const std::string & name ) const
    {
        return (fs::path(_path) / name).string();
    }

  private:
    std::string _path;
};


static bool
HasTool ( const std::string & tool )
{
    CmdBuffer cmdbuf;
    std::string cmd = "which " + ShellQuote(tool) + " 2>/dev/null";
    if ( ! cmdbuf.open(cmd) )
        return false;
    std::string line = cmdbuf.getLine();
    int status = cmdbuf.close();
    return (status == 0 && ! line.empty() && line[0] == '/');
}


static bool
GenerateWav ( const std::string & outpath, double seconds = 0.5 )
{
    std::string cmd;

    if ( HasTool("sox") )
    {
        cmd = "sox -n -r 44100 -c 2 -b 16 " + ShellQuote(outpath)
            + " synth " + std::to_string(seconds) + " sine 440 2>/dev/null";
    }
    else if ( HasTool("ffmpeg") )
    {
        cmd = "ffmpeg -nostdin -y -loglevel error -f lavfi -i sine=frequency=440:sample_rate=44100:duration="
            + std::to_string(seconds) + " -ac 2 -c:a pcm_s16le " + ShellQuote(outpath);
    }
    else
    {
        return false;
    }

    CmdBuffer cmdbuf;
    if ( ! cmdbuf.open(cmd) )
        return false;
    StringBuffer lines;
    cmdbuf.getAllLines(lines);
    int status = cmdbuf.close();
    return (status == 0 && fs::exists(outpath) && fs::file_size(outpath) > 44);
}


static bool
IsValidWavFile ( const std::string & path )
{
    std::ifstream in(path, std::ios::binary);
    if ( ! in.is_open() )
        return false;

    char hdr[12] = {0};
    in.read(hdr, sizeof(hdr));
    if ( in.gcount() != 12 )
        return false;

    return (std::memcmp(hdr, "RIFF", 4) == 0 && std::memcmp(hdr + 8, "WAVE", 4) == 0);
}


// -------------------------------------------------------------------------
// Unit Tests
// -------------------------------------------------------------------------

static bool
test_shell_quote()
{
    CHECK(ShellQuote("simple.wav") == "'simple.wav'");
    CHECK(ShellQuote("my song.wav") == "'my song.wav'");
    CHECK(ShellQuote("it's.wav") == "'it'\\''s.wav'");
    CHECK(ShellQuote("$(touch /tmp/pwn).wav") == "'$(touch /tmp/pwn).wav'");
    CHECK(ShellQuote("`id`;rm -rf /.wav") == "'`id`;rm -rf /.wav'");
    return true;
}


static bool
test_get_encoding()
{
    CHECK(TransFile::GetEncoding("track.wav")  == AUDIO_WAV);
    CHECK(TransFile::GetEncoding("track.WAV")  == AUDIO_WAV);
    CHECK(TransFile::GetEncoding("track.pcm")  == AUDIO_RAW);
    CHECK(TransFile::GetEncoding("track.raw")  == AUDIO_RAW);
    CHECK(TransFile::GetEncoding("track.mp3")  == AUDIO_MP3);
    CHECK(TransFile::GetEncoding("track.MP3")  == AUDIO_MP3);
    CHECK(TransFile::GetEncoding("track.mp4")  == AUDIO_MP4);
    CHECK(TransFile::GetEncoding("track.m4a")  == AUDIO_AAC);
    CHECK(TransFile::GetEncoding("track.aac")  == AUDIO_AAC);
    CHECK(TransFile::GetEncoding("track.flac") == AUDIO_FLAC);
    CHECK(TransFile::GetEncoding("track.FLAC") == AUDIO_FLAC);
    CHECK(TransFile::GetEncoding("track.ogg")  == AUDIO_OGG);
    CHECK(TransFile::GetEncoding("track.shn")  == AUDIO_SHN);
    CHECK(TransFile::GetEncoding("noext")      == AUDIO_UNK);
    CHECK(TransFile::GetEncoding(".hidden")    == AUDIO_UNK);
    CHECK(TransFile::GetEncoding("track.txt")  == AUDIO_UNK);
    return true;
}


static bool
test_transfile_tags_and_null_safety()
{
    TransFile::AllowAnyTag(false);

    TransFile missing("/tmp/transam_does_not_exist_12345.mp3", AUDIO_MP3);
    CHECK( ! missing.readTags() );
    CHECK( ! missing.saveTags() );
    CHECK( ! missing.haveTags() );
    CHECK(missing.getTag("ARTIST").empty());

    // Canonical alias normalization
    CHECK(missing.setTag("TRACKNO", "03"));
    CHECK(missing.getTag("TRACKNUMBER") == "03");
    CHECK(missing.setTag("TRACK", "Test Song"));
    CHECK(missing.getTag("TITLE") == "Test Song");
    CHECK( ! missing.setTag("CUSTOMTAG", "val") );
    CHECK( ! missing.setTag("", "val") );

    // Custom tags enabled
    TransFile::AllowAnyTag(true);
    CHECK(missing.setTag("CUSTOMTAG", "custom_value"));
    CHECK(missing.getTag("CUSTOMTAG") == "custom_value");
    TransFile::AllowAnyTag(false);

    // Corrupt / non-audio file should not crash TagLib readTags/saveTags
    TempDir tmp("transam_corrupt");
    std::string junk = tmp.join("junk.mp3");
    {
        std::ofstream out(junk, std::ios::binary);
        out << "not a real mp3 file";
    }
    TransFile bad(junk, AUDIO_MP3);
    // Must not segfault regardless of whether TagLib returns null tag or empty tag
    (void) bad.readTags();
    return true;
}


static bool
test_exec_command_generation()
{
    Encoder encMp3(AUDIO_MP3, 192);
    std::string mp3Cmd = encMp3.getEncoderExec("in file.wav", "out file.mp3");
    CHECK(mp3Cmd.find("lame") == 0);
    CHECK(mp3Cmd.find("-b 192") != std::string::npos);
    CHECK(mp3Cmd.find("'in file.wav'") != std::string::npos);
    CHECK(mp3Cmd.find("'out file.mp3'") != std::string::npos);

    Encoder encAac(AUDIO_AAC, 256);
    encAac.clobber(true);
    std::string aacCmd = encAac.getEncoderExec("in.wav", "out.m4a");
    CHECK(aacCmd.find("ffmpeg") == 0);
    CHECK(aacCmd.find("-nostdin") != std::string::npos);
    CHECK(aacCmd.find(" -y ") != std::string::npos || aacCmd.find(" -y") != std::string::npos);
    CHECK(aacCmd.find("-b:a 256k") != std::string::npos);

    Encoder encOgg(AUDIO_OGG, 160);
    std::string oggCmd = encOgg.getEncoderExec("in.wav", "out.ogg");
    CHECK(oggCmd.find("oggenc") == 0);
    CHECK(oggCmd.find("-b 160") != std::string::npos);
    CHECK(oggCmd.find("-o 'out.ogg'") != std::string::npos);

    Decoder dec;
    dec.clobber(true);
    TransFile mp3File("song.mp3", AUDIO_MP3);
    std::string decMp3 = dec.getDecoderExec(mp3File, "song.wav");
    size_t inPos  = decMp3.find("'song.mp3'");
    size_t outPos = decMp3.find("'song.wav'");
    CHECK(inPos != std::string::npos && outPos != std::string::npos);
    CHECK(inPos < outPos);  // lame --decode expects <infile> <outfile>

    TransFile oggFile("song.ogg", AUDIO_OGG);
    std::string decOgg = dec.getDecoderExec(oggFile, "song.wav");
    CHECK(decOgg.find("oggdec") == 0);
    CHECK(decOgg.find("--output='song.wav'") != std::string::npos);

    TransFile flacFile("song.flac", AUDIO_FLAC);
    std::string decFlac = dec.getDecoderExec(flacFile, "song.wav");
    CHECK(decFlac.find("flac") == 0);
    CHECK(decFlac.find(" -f") != std::string::npos);

    return true;
}


// -------------------------------------------------------------------------
// Codec Integration Tests (Encode + Decode Roundtrips)
// -------------------------------------------------------------------------

static bool
run_codec_roundtrip ( encoding_t          encType,
                      const std::string & ext,
                      const std::string & requiredEnc,
                      const std::string & requiredDec,
                      int                 bitrate = TRANSAM_DEFAULT_BITRATE )
{
    if ( ! HasTool(requiredEnc) || ! HasTool(requiredDec) )
    {
        std::cout << "  [SKIP] missing codec tool(s): " << requiredEnc
                  << " / " << requiredDec << std::endl;
        ++g_skipped;
        return true;
    }

    TempDir tmp("transam_rt_" + ext);
    CHECK( ! tmp.path().empty() );

    std::string srcWav     = tmp.join("source.wav");
    std::string encodedPath = tmp.join("encoded." + ext);
    std::string decodedWav = tmp.join("decoded.wav");

    CHECK(GenerateWav(srcWav));
    CHECK(IsValidWavFile(srcWav));

    // Prepare source WAV TransFile with tags
    TransFile inWav(srcWav, AUDIO_WAV);
    CHECK(inWav.setTag("ARTIST", "TransAM Artist"));
    CHECK(inWav.setTag("ALBUM", "Test Album"));
    CHECK(inWav.setTag("TITLE", "Sine 440Hz"));
    CHECK(inWav.setTag("TRACKNUMBER", "1"));

    // Encode WAV -> target codec
    Encoder encoder(encType, bitrate);
    TransFile outEncoded(encodedPath, encType);
    CHECK(encoder.encode(inWav, outEncoded));
    CHECK(fs::exists(encodedPath) && fs::file_size(encodedPath) > 0);

    // Clobber protection: second encode without clobber must fail
    TransFile outDup(encodedPath, encType);
    CHECK( ! encoder.encode(inWav, outDup) );

    // Clobber enabled: second encode must succeed
    encoder.clobber(true);
    CHECK(encoder.encode(inWav, outDup));

    // Verify metadata tags were written to the encoded file
    TransFile verifyEncoded(encodedPath, encType);
    CHECK(verifyEncoded.haveTags());
    CHECK(verifyEncoded.getTag("ARTIST") == "TransAM Artist");
    CHECK(verifyEncoded.getTag("ALBUM")  == "Test Album");
    CHECK(verifyEncoded.getTag("TITLE")  == "Sine 440Hz");

    // Decode target codec -> WAV
    Decoder decoder;
    TransFile outDecoded(decodedWav, AUDIO_WAV);
    CHECK(decoder.decode(verifyEncoded, outDecoded));
    CHECK(IsValidWavFile(decodedWav));
    CHECK(fs::file_size(decodedWav) > 44);

    // Verify tags propagated in memory to decoded TransFile
    CHECK(outDecoded.getTag("ARTIST") == "TransAM Artist");
    CHECK(outDecoded.getTag("TITLE")  == "Sine 440Hz");

    // Decoder clobber protection
    TransFile outDecodedDup(decodedWav, AUDIO_WAV);
    CHECK( ! decoder.decode(verifyEncoded, outDecodedDup) );
    decoder.clobber(true);
    CHECK(decoder.decode(verifyEncoded, outDecodedDup));

    return true;
}


static bool
test_roundtrip_mp3()
{
    return run_codec_roundtrip(AUDIO_MP3, "mp3", MP3_ENCODER, MP3_DECODER, 192);
}


static bool
test_roundtrip_flac()
{
    return run_codec_roundtrip(AUDIO_FLAC, "flac", FLAC_ENCODER, FLAC_DECODER, 256);
}


static bool
test_roundtrip_aac()
{
    return run_codec_roundtrip(AUDIO_AAC, "m4a", AAC_ENCODER, AAC_DECODER, 128);
}


static bool
test_roundtrip_ogg()
{
    return run_codec_roundtrip(AUDIO_OGG, "ogg", OGG_ENCODER, OGG_DECODER, 160);
}


static bool
test_directory_transcode_pipeline()
{
    if ( ! HasTool(FLAC_ENCODER) || ! HasTool(MP3_ENCODER) )
    {
        std::cout << "  [SKIP] missing flac or lame" << std::endl;
        ++g_skipped;
        return true;
    }

    TempDir tmp("transam_dir");
    std::string inDir  = tmp.join("in");
    std::string outDir = tmp.join("out");
    fs::create_directories(inDir);
    fs::create_directories(outDir);

    // Seed two tagged FLAC files in inDir
    for ( int i = 1; i <= 2; ++i )
    {
        std::string wavPath  = tmp.join("seed_" + std::to_string(i) + ".wav");
        std::string flacPath = (fs::path(inDir) / ("track0" + std::to_string(i) + ".flac")).string();
        CHECK(GenerateWav(wavPath, 0.3));

        TransFile w(wavPath, AUDIO_WAV);
        w.setTag("ARTIST", "Dir Artist");
        w.setTag("TITLE", "Track " + std::to_string(i));

        Encoder flacEnc(AUDIO_FLAC);
        TransFile f(flacPath, AUDIO_FLAC);
        CHECK(flacEnc.encode(w, f));
    }

    // Decode directory -> WAVs in outDir
    Decoder decoder;
    TransFileList wavs, mp3s;
    CHECK(decoder.decodePath(wavs, inDir, outDir));
    CHECK(wavs.size() == 2);

    // Encode WAVs -> MP3s in outDir, erasing intermediate WAVs
    Encoder mp3Enc(AUDIO_MP3, 192);
    mp3Enc.erase(true);
    CHECK(mp3Enc.encodeFiles(wavs, mp3s, outDir));
    CHECK(mp3s.size() == 2);

    for ( const auto & mf : mp3s )
    {
        CHECK(fs::exists(mf.getFileName()));
        TransFile checkTags(mf.getFileName(), AUDIO_MP3);
        CHECK(checkTags.getTag("ARTIST") == "Dir Artist");
    }

    // Verify intermediate WAVs were erased
    for ( const auto & wf : wavs )
        CHECK( ! fs::exists(wf.getFileName()) );

    return true;
}


static bool
test_raw_pcm_decode()
{
    if ( ! HasTool(FLAC_ENCODER) || ! HasTool(MP3_ENCODER) )
    {
        std::cout << "  [SKIP] missing flac or lame" << std::endl;
        ++g_skipped;
        return true;
    }

    TempDir tmp("transam_raw");
    std::string wavPath  = tmp.join("src.wav");
    std::string flacPath = tmp.join("src.flac");
    std::string pcmPath  = tmp.join("out.pcm");

    CHECK(GenerateWav(wavPath, 0.3));

    TransFile w(wavPath, AUDIO_WAV);
    TransFile f(flacPath, AUDIO_FLAC);
    Encoder enc(AUDIO_FLAC);
    CHECK(enc.encode(w, f));

    Decoder dec;
    dec.raw(true);
    TransFile p(pcmPath, AUDIO_RAW);
    CHECK(dec.decode(f, p));
    CHECK(fs::exists(pcmPath) && fs::file_size(pcmPath) > 0);
    CHECK( ! IsValidWavFile(pcmPath) );  // raw PCM must NOT have RIFF header

    return true;
}


static bool
test_command_injection_immunity()
{
    if ( ! HasTool(FLAC_ENCODER) )
    {
        std::cout << "  [SKIP] missing flac" << std::endl;
        ++g_skipped;
        return true;
    }

    TempDir tmp("transam_sec");
    std::string marker = "transam_pwn_marker_test";
    std::error_code ec;
    fs::remove(marker, ec);

    // Malicious filename containing $(), single quotes, and semicolon (no '/')
    std::string evilWav  = tmp.join("song $(touch " + marker + "); 'quoted'.wav");
    std::string evilFlac = tmp.join("song $(touch " + marker + "); 'quoted'.flac");
    std::string evilOut  = tmp.join("decoded $(touch " + marker + "); 'quoted'.wav");

    CHECK(GenerateWav(evilWav, 0.25));

    TransFile inWav(evilWav, AUDIO_WAV);
    TransFile outFlac(evilFlac, AUDIO_FLAC);
    Encoder enc(AUDIO_FLAC);
    CHECK(enc.encode(inWav, outFlac));
    CHECK( ! fs::exists(marker) );
    CHECK(fs::exists(evilFlac));

    TransFile outWav(evilOut, AUDIO_WAV);
    Decoder dec;
    CHECK(dec.decode(outFlac, outWav));
    CHECK( ! fs::exists(marker) );
    CHECK(IsValidWavFile(evilOut));

    fs::remove(marker, ec);
    return true;
}


// -------------------------------------------------------------------------
// Main
// -------------------------------------------------------------------------

int
main ( int argc, char ** argv )
{
    (void) argc;
    (void) argv;

    if ( ! HasTool("sox") && ! HasTool("ffmpeg") )
    {
        std::cerr << "ERROR: Neither 'sox' nor 'ffmpeg' is available to generate WAV fixtures."
                  << std::endl;
        return 1;
    }

    std::cout << "=== TransAM Test Suite ===" << std::endl;
    std::cout << "WAV generator: " << (HasTool("sox") ? "sox" : "ffmpeg") << std::endl;

    RUN_TEST(test_shell_quote);
    RUN_TEST(test_get_encoding);
    RUN_TEST(test_transfile_tags_and_null_safety);
    RUN_TEST(test_exec_command_generation);
    RUN_TEST(test_roundtrip_mp3);
    RUN_TEST(test_roundtrip_flac);
    RUN_TEST(test_roundtrip_aac);
    RUN_TEST(test_roundtrip_ogg);
    RUN_TEST(test_directory_transcode_pipeline);
    RUN_TEST(test_raw_pcm_decode);
    RUN_TEST(test_command_injection_immunity);

    std::cout << "=== Results: " << g_passed << " passed, "
              << g_failed << " failed, "
              << g_skipped << " skipped ===" << std::endl;

    return (g_failed == 0) ? 0 : 1;
}
