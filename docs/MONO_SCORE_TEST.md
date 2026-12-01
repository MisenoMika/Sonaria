# Mary Had a Little Lamb 单音乐谱回归测试

## 参考与音频核对

`assets/mary-had-a-little-lamb.png` 的高音旋律共 26 个事件、32 拍（E5 D5 C5 D5 等），同时包含持续 G4 等低声部全音符。`assets/mary_had_a_little_lamb.mp3`（19.715 s）频谱存在 G3 与 E4 等同时发声的峰；上声部实际低于谱面一个八度。谱通量起音约每 0.6 秒，首拍约 0.06 秒（100 BPM）。因此原录音不是只有一个基频的输入，且音名八度不能直接与谱面一致。

严格按谱面测试原录音的 mono 结果为 0/26（没有正确八度的目标）；显式把参考降八度 `--transpose -12` 后，mono 9/26，稳定窗口 23.42%，反映多声部不满足 YIN 前提，而不是纯单音算法准确率。可选 melody 模式按降八度参考得到 26/26 事件、95.27% 稳定窗口一致率；仍有少数过渡或持续伴奏干扰，不能宣称对所有音乐都能准确分离。

## 真正的单音测试

通过独立谱面转录 `tests/score_fixtures.py` 生成无伴奏 WAV：每个时刻只生成一个基频及其二、三次谐波，音符有 10 ms 起止包络。按谱面 C5～G5、100 BPM、19.2 s 乐音 + 1 s 静音，不把预期序列传给算法。使用与固件相同 YIN 和稳定跟踪器进行评分。

```sh
python tests/simulate_score.py --score mary --mode mono --synthesize --check --csv /tmp/mary-mono.csv
python tests/score_fixtures.py mary /tmp/sonaria-mary-monophonic.wav --timbre harmonic
python tests/simulate_score.py /tmp/sonaria-mary-monophonic.wav --score mary --mode mono --check
```

## 延迟优化与实测模型

原 YIN 固定 512 点差分窗口，最大延迟 201 点，但从帧头开始读取，尾部 311 点（19.4375 ms）不会参与周期比较。将窗口起点改为 `1024-512-201=311`，比较跨度和计算量不变，使用最近采样。保留原 YIN 阈值、RMS 门限和四帧确认/128 ms 保持，不因音乐样本临时降低抗噪标准。

| 单音合成 Mary 指标 | 原窗口 | 帧末窗口 |
| --- | ---: | ---: |
| 乐谱事件识别 | 26/26 | 26/26 |
| 稳定窗口音名一致率 | 100% | 100% |
| 含换音全时段一致率 | 86.62% | 88.29% |
| 实际换音首次确认中位数 | 160 ms | 144 ms |
| 实际换音首次确认 P95 / 最大 | 176 / 176 ms | 160 / 160 ms |

稳定窗口为音符起点后 160 ms 到终点前 32 ms。延迟从谱面起点到首个确认帧末计算，不包含开发板计算与 OLED 传输；实际板端时间待测试。重复同音名的音符事件单独计分，换音延迟仅统计 MIDI 发生变化的事件。PC CTest 增加 `score_mary_mono`，验证 26/26、稳定窗口 100%、换音 P95 ≤160 ms。

## 实物测试指令

```sh
idf.py -DSONARIA_TEST=tuner -DSONARIA_PITCH_MODE=mono reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

播放生成的 `/tmp/sonaria-mary-monophonic.wav`；原始 MP3 是配伴奏的低八度版本，若要测试主旋律模式则使用 `-DSONARIA_PITCH_MODE=melody`。完整 Twinkle/通用乐谱仿真说明见 [MELODY_SIMULATION.md](MELODY_SIMULATION.md)。

仓库 `assets/` 内正确单音 WAV 已更新为钢琴采样；本报告的原始谐波合成基准仍可用 `--timbre harmonic` 或 `--synthesize` 复现。钢琴练习及错音文件详见 [assets/README.md](../assets/README.md)。
