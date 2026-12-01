# Sonaria Practice 实现与验收指南

当前开发分支 `feature/practice-mode`。设计见 [PRACTICE_MODE.md](PRACTICE_MODE.md)。硬件接线不变，所有音符判断为自由速度、音名与八度完全一致；不判时值、停顿、休止符、漏弹或多声部。

## 烧录和控制

在项目根目录执行：

```sh
idf.py -DSONARIA_TEST=practice -DSONARIA_PITCH_MODE=mono reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

UART0 使用原 115200 波特率。终端发送命令并按 Enter（CR/LF 均可，建议用普通串口终端；不要将输入发到仅作输出的 USB 端口）。开机默认 Mary、READY、debug off。进入 READY 后发送命令：

```text
help
list
select twinkle
start
```

`help` 列出全部串口命令和用途，在任意状态及 debug off 时均可调用，不改变练习进度。`stop` 停止，`restart` 重置并开始当前曲目，`debug on` / `debug off` 切换详细日志。练习中 `select` 和 `start` 被拒绝；可 `restart` 或先 `stop`。完成后保持 COMPLETE，`start`/`restart` 可再次开始。命令回复和真正的错误必定输出；正常模式无主动正确/状态日志（启动 ROM/Bootloader 自身日志除外）。

错音示例：

```text
ERROR song=twinkle note=3/42 bar=1 beat=3 expected=G4 actual=F4
```

OLED TARGET 采用三音符轮盘：左侧上一音、居中放大的当前待弹音、右侧下一音；前后音以较小的灰色字显示。首尾缺少相邻音时为 `--`，弹错时轮盘不推进。PLAYED 为最近一次已判断音，显示音分偏差；错音保持红色 WRONG，正确后绿色 OK 并推进，直到 COMPLETE 显示累计错误数。持续长按不算下一次同音。重复音需要新的音量起音或静音后发声；无明显包络变化的同音连奏不能保证区分。识别延迟由 YIN 窗口、4 帧确认和同音重新起音判定构成，显示保持事件驱动局部刷新。

## 录入乐谱

在根目录 `scores/` 新增 JSON 文件，字段 `id`、`title`、`bpm`（整数）、`time_signature`（如 `[4,4]`）、`notes` 数组，元素 `{"note":"C4","beats":1}`。拍数按四分音符计，可用 1/96 四分音符的整数倍（如 0.5、1.25；三连音可写 0.333333）。支持英文字母大写加可选升号及八度 0–9；标准频率必须在 80–2000 Hz。第一版不支持休止/和弦。小节位置按拍号分母计拍，beat 为 1-based；跨小节音符报告起始位置。使用唯一 ID，默认 Mary；若移除 Mary 则默认第一个内置曲目。CMake 依赖 JSON 和转换器；构建时 Python 验证并生成 C 常量，新增/改动乐谱自动生效，非法输入构建失败。生成的 C 文件在 build 中，不手动编辑。`tests/score_fixtures.py` 也使用此数据源。

## PC 回归

```sh
cmake -S tests -B /tmp/sonaria-host-tests
cmake --build /tmp/sonaria-host-tests
ctest --test-dir /tmp/sonaria-host-tests --output-on-failure
python tests/simulate_practice.py /tmp/sonaria-host-tests/simulate_practice mary assets/mary_had_a_little_lamb_monophonic.wav --check
python tests/simulate_practice.py /tmp/sonaria-host-tests/simulate_practice twinkle assets/twinkle_twinkle_monophonic.wav --check
python tests/test_practice_replay.py /tmp/sonaria-host-tests/simulate_practice
```

| 测试 | 结果 |
| --- | --- |
| Mary 正确音频 | 26/26，0 错误，P95 160 ms |
| Twinkle 正确音频 | 42/42，0 错误，P95 176 ms |
| Twinkle 插入 F4 错音再纠正 | 仅一条错误（第 3 音 G4），42/42 完成 |
| 持续同音、低频长音、重复发声、静音、白噪声 | 通过 |
| 错八度、音分偏差、停止/重启、错误格式、命令与 debug | 通过 |
| JSON 验证、小节位置及 OLED 状态绘图 | 通过 |

仿真使用生产版 C `practice_engine`，直接按 PCM 样本处理，包括包络、YIN、稳定确认和判定；给出的是音频时间到事件确认的延迟，不包含板端计算、扬声器/麦克风、SPI 和屏幕扫描。

硬件验收：音频已更新为钢琴采样，另有四个故意错音 WAV；详见 [assets/README.md](../assets/README.md)。播放 assets 内的两个正确单音 WAV（不是带伴奏 MP3）；每首播放前 select/start。再尝试故意弹错第三个音，检查 OLED 错误保持与上述串口格式；暂停数秒不应报错；长按 C4 不应连续推进。在 debug 模式检查 `compute_us`、起音及显示延迟，非 debug 模式检查只有错误和命令回复。真实环境中的起音区分、抗噪及 UART/OLED 运行仍需板端验证。

## 实时单音显示模式

练习固件新增运行时切换，无须重新烧录：

```text
mode live
mode practice
mode
```

`mode live` 停止正在进行的练习并保留原曲目、进度和错误计数，OLED 显示 LIVE PITCH、当前稳定音符、频率及音分偏差，持续采样，静音后清屏；不校验乐谱、不产生错音或推进。`mode practice` 返回原练习页面（之前进行中的练习为 STOPPED），使用 `start` 或 `restart` 从头开始。`mode` 查询当前模式；开机默认 practice。实时模式可用 `debug on/off` 查看识别诊断，非 debug 只输出命令回复和硬件错误。切换时清空音频跟踪历史，避免显示上个模式的旧音符。
