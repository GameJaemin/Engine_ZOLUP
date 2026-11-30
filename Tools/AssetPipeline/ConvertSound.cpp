// 로컬 도구 전용 구현이다. 기본 출력은 모노 44.1 kHz PCM16, float 옵션은 가공 전 스테이징용이다.
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MA_NO_DEVICE_IO
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#undef L
#undef C
#undef R

int main(int argc, char** argv)
{
	if (argc < 3) { std::fprintf(stderr, "Usage: ConvertSound input output [startSeconds] [durationSeconds] [sampleRate] [targetPeak, 0=preserve] [float] [channels]\n"); return 1; }
	const unsigned sampleRate = argc > 5 ? static_cast<unsigned>(std::atoi(argv[5])) : 44100;
	const float targetPeak = argc > 6 ? static_cast<float>(std::atof(argv[6])) : 0.75f;
	const unsigned channels = argc > 8 ? static_cast<unsigned>(std::atoi(argv[8])) : 1;
	if (channels < 1 || channels > 2) { return 1; }
	const bool floatOutput = argc > 7 && std::strcmp(argv[7], "float") == 0;
	if (sampleRate < 8000 || sampleRate > 192000 || !std::isfinite(targetPeak) || targetPeak < 0.0f || targetPeak > 1.0f) { return 1; }
	ma_decoder_config decoderConfig = ma_decoder_config_init(ma_format_f32, channels, sampleRate);
	ma_uint64 frameCount = 0;
	float* decoded = nullptr;
	if (ma_decode_file(argv[1], &decoderConfig, &frameCount, reinterpret_cast<void**>(&decoded)) != MA_SUCCESS) { return 2; }
	const double start = argc > 3 ? std::atof(argv[3]) : 0.0;
	const double duration = argc > 4 ? std::atof(argv[4]) : static_cast<double>(frameCount) / sampleRate;
	const ma_uint64 first = static_cast<ma_uint64>((std::max)(0.0, start) * sampleRate);
	const ma_uint64 last = (std::min)(frameCount, first + static_cast<ma_uint64>((std::max)(0.0, duration) * sampleRate));
	if (first >= last) { ma_free(decoded, nullptr); return 3; }
	float peak = 0.0f;
	for (ma_uint64 index = first * channels; index < last * channels; ++index) { peak = (std::max)(peak, std::abs(decoded[index])); }
	if (peak < 0.00001f) { ma_free(decoded, nullptr); return 4; }
	std::vector<short> samples(static_cast<std::size_t>((last - first) * channels));
	std::vector<float> floats(samples.size());
	const float gain = targetPeak > 0.0f ? targetPeak / peak : 1.0f;
	const float fadeFrames = floatOutput ? 0.0f : static_cast<float>((std::min)(ma_uint64{sampleRate / 200}, (last - first) / 4));
	for (std::size_t index = 0; index < samples.size(); ++index)
	{
		const float fade = fadeFrames > 0.0f ? (std::min)({1.0f, static_cast<float>(index / channels) / fadeFrames, static_cast<float>((samples.size() - 1 - index) / channels) / fadeFrames}) : 1.0f;
		floats[index] = decoded[first * channels + index] * gain * fade;
		samples[index] = static_cast<short>(std::clamp(floats[index], -1.0f, 1.0f) * 32767.0f);
	}
	ma_free(decoded, nullptr);
	const ma_encoder_config encoderConfig = ma_encoder_config_init(ma_encoding_format_wav, floatOutput ? ma_format_f32 : ma_format_s16, channels, sampleRate);
	ma_encoder encoder;
	if (ma_encoder_init_file(argv[2], &encoderConfig, &encoder) != MA_SUCCESS) { return 5; }
	ma_uint64 written = 0;
	const void* output = floatOutput ? static_cast<const void*>(floats.data()) : static_cast<const void*>(samples.data());
	const ma_result result = ma_encoder_write_pcm_frames(&encoder, output, last - first, &written);
	ma_encoder_uninit(&encoder);
	std::printf("%s: %.3fs, %u Hz, source peak %.3f\n", argv[2], static_cast<double>(last - first) / sampleRate, sampleRate, peak);
	return result == MA_SUCCESS && written == last - first ? 0 : 6;
}
