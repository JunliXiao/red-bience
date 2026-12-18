// 把混音器離線渲染成 16-bit 立體聲 WAV，用任何播放器試聽（還沒有即時輸出時的試聽方式）。
// 用法（在 audio/ 下編譯）：
//   g++ -std=c++17 -O2 -Iinclude -Isrc tests/render_wav.cpp src/ambience_mixer.cpp -o build/render_wav
//   build/render_wav 輸出.wav 場景(0 Matrix|1 Rain|2 Snow) 密度(0~1) 速度(0~1) 風(-1~1) 秒數 [master]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "ambience_mixer.h"

static void put32(std::FILE* f, std::uint32_t v) { for (int i = 0; i < 4; ++i) std::fputc((v >> (8 * i)) & 0xFF, f); }
static void put16(std::FILE* f, std::uint16_t v) { std::fputc(v & 0xFF, f); std::fputc(v >> 8, f); }

int main(int argc, char** argv) {
    if (argc < 7) { std::fprintf(stderr, "用法: %s out.wav scene density speed wind seconds [master]\n", argv[0]); return 2; }
    AudioState s;
    s.scene = static_cast<std::size_t>(std::atoi(argv[2]));
    s.density = static_cast<float>(std::atof(argv[3]));
    s.speed = static_cast<float>(std::atof(argv[4]));
    s.wind = static_cast<float>(std::atof(argv[5]));
    const float seconds = static_cast<float>(std::atof(argv[6]));
    MixerTuning t;
    if (argc > 7) t.master = static_cast<float>(std::atof(argv[7]));

    constexpr int SR = 48000;
    AmbienceMixer m(static_cast<float>(SR), t);
    m.setTarget(s);
    const int total = static_cast<int>(seconds * SR);
    std::vector<float> buf(2 * 4096);
    std::vector<std::int16_t> pcm;
    pcm.reserve(2 * static_cast<std::size_t>(total));
    for (int done = 0; done < total;) {
        const int n = total - done < 4096 ? total - done : 4096;
        m.render(buf.data(), n);
        for (int i = 0; i < 2 * n; ++i) pcm.push_back(static_cast<std::int16_t>(buf[i] * 32767.0f));
        done += n;
    }

    std::FILE* f = std::fopen(argv[1], "wb");
    if (!f) { std::perror("fopen"); return 1; }
    const std::uint32_t bytes = static_cast<std::uint32_t>(pcm.size() * 2);
    std::fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, SR); put32(f, SR * 4); put16(f, 4); put16(f, 16);
    std::fwrite("data", 1, 4, f); put32(f, bytes);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
    std::printf("wrote %s (%.1f s)\n", argv[1], seconds);
    return 0;
}
