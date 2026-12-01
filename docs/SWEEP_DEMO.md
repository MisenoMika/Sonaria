# 滑奏演示模式

用于演示实时单音识别的速率和准确度。预期序列为 C3 至 C6 的 22 个白键，不包括黑键。

## 使用

- `mode demo`：立即开始，依据第一个确认音符自动判断方向（低于或等于 F#4 向上，否则向下）。
- `mode demo up`：指定左至右（C3 → C6）。
- `mode demo down`：指定右至左（C6 → C3）。
- `restart` 或 `start`：按所选方向重新开始。
- `stop`：提前结算。
- `mode live`、`mode practice`：返回其他模式。

推荐现场演示采用明确方向，避免首音误识别导致方向判断错误。

## 统计

使用 live 模式的 16 ms 帧移、两帧确认。只有确认的新音名才记入序列，持续相同音名不重复计数；HOLD/PENDING 不计数。错音也计入，不阻塞后续识别。记满 22 个音立即结算。从最近一次记入新音名起，满 1.5 秒仍无新音名，就在下一次分析帧结算。首音出现前持续等待。

准确度 = (22 - 序列编辑距离) / 22 × 100%；编辑距离包含替换、插入、删除，因此漏音不会导致后续音符整体错位。22 次确认后停止，若额外误识别使计数提前达到 22，随后未听到的预期音也会反映在编辑距离中。

速率 = (确认音符数 - 1) / 首末确认间隔秒数；这是观察到的识别音符速率，不是分析帧率，也不是实际演奏速率（存在漏音时二者不同）。

OLED 显示方向、确认进度、最近音名、实时速率、进度条；结算后显示准确度、错误数和最终速率。串口即使 debug off 也会输出 DEMO RESULT、DEMO NOTES 和逐条 DEMO ERROR。错音明细使用与准确度相同的最小编辑距离对齐；正确的音符不输出错误行。

```text
DEMO ERROR type=WRONG expected_pos=5 actual_pos=5 expected=G3 actual=G#3
DEMO ERROR type=MISSING expected_pos=8 actual_pos=0 expected=C4 actual=--
DEMO ERROR type=EXTRA expected_pos=0 actual_pos=3 expected=-- actual=D#3
```

WRONG 为错音，MISSING 为漏音，EXTRA 为额外识别的音符。位置按滑奏方向从 1 开始计数；0 和 -- 表示该侧不存在对应音符。若存在多个等价对齐方案，优先保留匹配音符，再优先替换。自动方向尚未确定时提前 stop，漏音明细按上行顺序列出。

## 仿真

```sh
cmake -S tests -B /tmp/sonaria-host-tests
cmake --build /tmp/sonaria-host-tests
ctest --test-dir /tmp/sonaria-host-tests --output-on-failure
python tests/simulate_sweep.py /tmp/sonaria-host-tests/simulate_sweep --wav-dir /tmp/sonaria-sweep
```

钢琴采样模拟（GeneralUser GS）在每音 100、120、150 ms 时，上行和下行均 22/22、100% 准确；100 ms 的识别速率为上行 10.17、下行 9.79 音/秒。测试不含真实麦克风、房间混响或 OLED 刷新延迟。推荐实机从 150 ms/音开始测试。
