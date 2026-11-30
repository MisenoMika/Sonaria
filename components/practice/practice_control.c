#include "practice_control.h"  // 使用三模式分流、串口命令和结果报告接口。
#include <stdio.h>  // 使用标准文本输出或格式化函数。
#include <string.h>  // 使用 C 字符串和内存块操作。
#include <ctype.h>  // 识别命令首尾需要去除的空白字符。
#include <inttypes.h>  // 为串口打印提供与整数位宽匹配的格式宏。
void practice_control_init(practice_control_t *c)  // 上电时选好默认乐谱和模式，并清空上次音频的识别状态。
{
    c->debug = false;  // 上电先关闭串口详细日志。
    c->demo_direction = SWEEP_AUTO;  // 滑奏的默认方向由第一个确认音推断。
    sweep_demo_start(&c->demo, SWEEP_AUTO);  // 先清空滑奏缓冲，使它随时可以开始一轮。
    c->mode = PRACTICE_MODE_SCORE;  // 默认进入跟谱待命状态。
    const practice_score_t *score = practice_score_find("mary");  // 按编号在曲库中找默认曲目 mary。
    practice_session_select(&c->engine.session, score ? score : &practice_scores[0]);  // 优先选 mary，找不到时改用曲库第一首。
    practice_engine_reset_audio(&c->engine);  // 清除旧音高和起音历史，准备第一批样本。
}
bool practice_control_listening(const practice_control_t *c)  // 决定这个样本是否要送入算法：基本识别一直监听，跟谱要先开始，滑奏完成后停止收音。
{
    if (c->mode == PRACTICE_MODE_DEMO)  // 滑奏是否继续收音取决于本轮是否结束。
        return !c->demo.complete;  // 只要尚未结算，就继续收新样本。
    return c->mode == PRACTICE_MODE_LIVE || c->engine.session.state == PRACTICE_ACTIVE;  // 基本模式一直收音；跟谱只在会话已开始时收音。
}
bool practice_control_sample(practice_control_t *c, float sample, bool *has_event,  // 主循环每次传入一个归一化振幅；返回真表示分析完一帧，has_event 单独表示判出了跟谱事件。
                             practice_result_t *result)  // 若产生跟谱事件，通过 result 回传判分详情。
{
    if (c->mode != PRACTICE_MODE_SCORE)  // 基本识别和滑奏进入同一条快速音高支路。
    {
        *has_event = false;  // 基本识别与滑奏都不产生跟谱事件。
        if (c->mode == PRACTICE_MODE_DEMO)  // 滑奏还要维护自己的时钟和音序。
        {
            if (c->demo.complete)  // 本轮已经结束时不再处理额外的点。
                return false;  // 告诉主循环本次没有生成新帧。
            sweep_demo_tick(&c->demo);  // 每来一个采样点就推进滑奏时钟，以采样数计演奏时长。
        }
        bool frame = practice_engine_live_sample(&c->engine, sample);  // 两个模式共用快速音高跟踪；一个采样点不一定能凑够一帧。
        if (frame && c->mode == PRACTICE_MODE_DEMO)  // 刚完成一帧并且处于滑奏模式时才追加判断。
            sweep_demo_update(&c->demo, &c->engine.pitch);  // 只有产生新分析帧，滑奏模式才有新的判断可用。
        return frame;  // 把是否完成一帧原样返回主循环。
    }
    return practice_engine_sample(&c->engine, sample, has_event, result);  // 跟谱单独走这条路，除音高外还检查是否重新起音。
}
static void reply(practice_emit_fn emit, void *ctx, const char *text) { emit(text, ctx); }  // 通过入口传来的 emit 回调，把一行命令应答送往串口。
bool practice_control_command(practice_control_t *c, const char *line, practice_emit_fn emit,  // 解析串口送来的一整行命令；返回真时主循环会同步调试记录并刷新画面。
                              void *ctx)  // ctx 原样传给输出回调，可携带调用方的上下文。
{
    char cmd[80];  // 为修剪过的命令留出 80 字节。
    size_t len = strlen(line);  // 先数出收到的命令字符数。
    if (len >= sizeof cmd)  // 输入长度达到数组容量就放不下末尾的零。
    {
        reply(emit, ctx, "ERROR command too long");  // 告诉串口端该命令超过允许长度。
        return false;  // 拒绝本条命令，界面无需更新。
    }
    while (*line && isspace((unsigned char)*line))  // 跳过开头空白，后面再修剪末尾空白，保留中间的命令参数。
    {
        ++line;  // 将起始指针越过一个前导空白。
        --len;  // 同时扣除被跳过的字符数。
    }
    while (len && isspace((unsigned char)line[len - 1]))  // 检查有效内容的末尾是否还有空白。
        --len;  // 逐个扣除尾部空白字符。
    memcpy(cmd, line, len);  // 只复制修剪后仍有效的字符。
    cmd[len] = 0;  // 末尾补零以便后续调用 strcmp。
    if (!len)  // 全是空白的命令修剪后长度为零。
        return false;  // 空命令不产生状态变化。
    practice_session_t *s = &c->engine.session;  // s 指向当前乐谱会话，供选曲、开始和停止使用。
    char out[160];  // 预留给格式化应答的本地字符串。
    if (strcmp(cmd, "help") == 0)  // help 请求只输出说明。
    {
        static const char *const commands[] = {  // 将每一行帮助文本保存在只读数组中。
            "Practice commands:",  // 帮助列表标题。
            "  help           Show this help",  // 显示命令帮助。
            "  list           List available scores",  // 列出曲库中的曲目。
            "  mode           Show active mode",  // 查询当前模式。
            "  mode live      Show live single-note pitch",  // 进入实时单音识别。
            "  mode demo [up|down] Start 22-key sweep (default auto)",  // 开始一轮滑奏，可指定上行或下行。
            "  mode practice  Return to score practice",  // 切回跟谱训练。
            "  select <id>    Select score while stopped or ready",  // 停止或待命时按编号选曲。
            "  start          Start selected score from the beginning",  // 从头开始当前乐谱。
            "  stop           Stop current practice",  // 停止本轮练习。
            "  restart        Reset and start selected score",  // 重置并重新开始当前曲目。
            "  debug on       Enable detailed diagnostic output",  // 打开详细日志。
            "  debug off      Disable detailed diagnostic output",  // 关闭详细日志。
        };
        for (size_t i = 0; i < sizeof commands / sizeof commands[0]; ++i)  // 用数组总大小除以单项大小，遍历全部帮助行。
            reply(emit, ctx, commands[i]);  // 把这一行帮助文字发到串口。
        return false;  // 帮助查询结束，保持原界面。
    }
    if (strcmp(cmd, "list") == 0)  // 枚举板上已有乐谱，用串口输出编号、标题、音符数和速度。
    {
        for (size_t i = 0; i < practice_score_count; ++i)  // 遍历板上编译好的每一首曲目。
        {
            const practice_score_t *p = &practice_scores[i];  // 指向当前要介绍的曲目。
            snprintf(out, sizeof out, "SCORE %s %s notes=%zu bpm=%u", p->id, p->title, p->count,  // 将曲目编号、名称和音符数写进应答缓冲。
                     p->bpm);  // 补上曲目的每分钟拍数。
            reply(emit, ctx, out);  // 输出本首曲目信息。
        }
        return false;  // 只列曲库，无需刷新画面。
    }
    if (strcmp(cmd, "mode") == 0)  // 没有附加参数的 mode 用于查询。
    {
        reply(emit, ctx, c->mode == PRACTICE_MODE_DEMO ? "MODE demo" :  // 当前是滑奏时输出 demo。
                         c->mode == PRACTICE_MODE_LIVE ? "MODE live" : "MODE practice");  // 其余两种情况分别报告 live 或 practice。
        return false;  // 模式查询结束，维持原状态。
    }
    if (strcmp(cmd, "mode demo") == 0 || strcmp(cmd, "mode demo up") == 0 ||  // 识别自动方向和上行滑奏命令。
        strcmp(cmd, "mode demo down") == 0)  // 同时接受明确指定下行的命令。
    {
        if (s->state == PRACTICE_ACTIVE)  // 如果正在练习乐谱，先退出本轮跟谱。
            practice_session_stop(s);  // 将跟谱会话标记为停止。
        c->mode = PRACTICE_MODE_DEMO;  // 把当前模式切到滑奏演示。
        c->demo_direction = strcmp(cmd, "mode demo up") == 0 ? SWEEP_UP :  // 用户指定 up 时锁定上行方向。
                            strcmp(cmd, "mode demo down") == 0 ? SWEEP_DOWN : SWEEP_AUTO;  // 指定 down 时下行，否则由首音自动推断。
        sweep_demo_start(&c->demo, c->demo_direction);  // 按指定或自动方向新开一轮滑奏，随后清除原模式的音高历史。
        practice_engine_reset_audio(&c->engine);  // 清掉上一模式的采样窗口和确认记录。
        reply(emit, ctx, "OK mode demo");  // 返回滑奏模式已启用的应答。
        return true;  // 返回真，请主循环发布新的模式画面。
    }
    if (c->mode == PRACTICE_MODE_DEMO)  // 已在滑奏模式时，优先用滑奏规则处理命令。
    {
        if (strcmp(cmd, "start") == 0 || strcmp(cmd, "restart") == 0) {  // 在滑奏中，start 与 restart 都开启新的一轮。
            sweep_demo_start(&c->demo, c->demo_direction);  // 清空旧音序，沿用当前方向设置。
            practice_engine_reset_audio(&c->engine);  // 也清掉旧的音高跟踪状态。
            reply(emit, ctx, "OK demo started");  // 通知串口端演示已经开始。
            return true;  // 通知主循环刷新滑奏进度。
        }
        if (strcmp(cmd, "stop") == 0) {  // 在滑奏中收到 stop 命令，尝试结束本轮。
            if (!c->demo.complete) {  // 尚未结算时才生成最终成绩。
                sweep_demo_finish(&c->demo);  // 手动停止滑奏也会结算已记录的部分。
                practice_control_report_demo(c, emit, ctx);  // 结束后立刻通过串口输出本轮总结。
            }
            return true;  // 让界面显示停止或完成后的结果。
        }
        if (strncmp(cmd, "select ", 7) == 0) {  // 滑奏期间遇到选曲命令，提示先切换到跟谱。
            reply(emit, ctx, "ERROR command switch to mode practice first");  // 输出模式不匹配的说明。
            return false;  // 命令未执行，无需刷新。
        }
    }
    if (strcmp(cmd, "mode live") == 0 || strcmp(cmd, "mode practice") == 0)  // 处理切回实时识别或跟谱的命令。
    {
        practice_mode_t next =  // 暂存用户要切换到的目标模式。
            strcmp(cmd, "mode live") == 0 ? PRACTICE_MODE_LIVE : PRACTICE_MODE_SCORE;  // 根据命令文本决定目标模式枚举。
        if (next == c->mode)  // 如果已经处于目标模式，保留现有状态。
        {
            reply(emit, ctx, next == PRACTICE_MODE_LIVE ? "OK mode live" : "OK mode practice");  // 确认当前已经是所请求的模式。
            return false;  // 无实际变化，不清空已有识别历史。
        }
        if (s->state == PRACTICE_ACTIVE)  // 离开正在运行的跟谱练习前先停止它。
            practice_session_stop(s);  // 避免原会话在新模式下继续推进。
        c->mode = next;  // 写入新的工作模式。
        practice_engine_reset_audio(&c->engine);  // 模式切换后重新积累音频，防止把旧模式的末尾当成新模式的开头。
        reply(emit, ctx, next == PRACTICE_MODE_LIVE ? "OK mode live" : "OK mode practice");  // 告诉串口端切换已完成。
        return true;  // 请求发布新画面。
    }
    if (c->mode == PRACTICE_MODE_LIVE &&  // 实时模式下只接受该模式支持的命令。
        (strncmp(cmd, "select ", 7) == 0 || strcmp(cmd, "start") == 0 ||  // 选曲和开始练习属于跟谱操作。
         strcmp(cmd, "restart") == 0 || strcmp(cmd, "stop") == 0))  // 重练和停止练习也需要先切换模式。
    {
        reply(emit, ctx, "ERROR command switch to mode practice first");  // 向用户提示先切回跟谱模式。
        return false;  // 保留原模式继续收音。
    }
    if (strncmp(cmd, "select ", 7) == 0)  // 命令以 select 和空格开头时，后面应是曲目编号。
    {
        if (s->state == PRACTICE_ACTIVE)  // 正在跟谱的过程中不能直接换曲。
        {
            reply(emit, ctx, "ERROR command stop practice before select");  // 提示先停止练习再选曲。
            return false;  // 此次选曲不生效。
        }
        const practice_score_t *score = practice_score_find(cmd + 7);  // 用 select 后面的曲目编号查找乐谱。
        if (!score)  // 曲库查不到这个编号时无法开始新会话。
        {
            reply(emit, ctx, "ERROR command unknown score");  // 返回未知曲目的错误信息。
            return false;  // 继续使用原曲目。
        }
        practice_session_select(s, score);  // 曲目有效，把它设为新目标并回到待命状态。
        practice_engine_reset_audio(&c->engine);  // 清除上首曲目的音高和起音记录。
        snprintf(out, sizeof out, "OK selected %s", score->id);  // 应答中写出实际选中的曲目编号。
        reply(emit, ctx, out);  // 发送选曲成功消息。
        return true;  // 请求界面显示新曲目的第一个目标。
    }
    if (strcmp(cmd, "start") == 0 || strcmp(cmd, "restart") == 0)  // 处理开始或重新开始跟谱的命令。
    {
        if (!practice_session_start(s, strcmp(cmd, "restart") == 0))  // start 和 restart 都从曲首开始，只有 restart 允许中途重新开始。
        {
            reply(emit, ctx, "ERROR command already active or no score");  // 开始失败时提示检查状态或曲目。
            return false;  // 失败后保留当前会话。
        }
        practice_engine_reset_audio(&c->engine);  // 成功开始后从干净的采样窗口起步。
        snprintf(out, sizeof out, "OK started %s", s->score->id);  // 把启动的曲目编号写进应答。
        reply(emit, ctx, out);  // 向串口确认练习已开始。
        return true;  // 让主循环刷新谱面和调试状态。
    }
    if (strcmp(cmd, "stop") == 0)  // 处理跟谱停止命令。
    {
        practice_session_stop(s);  // 把会话切换为已停止。
        practice_engine_reset_audio(&c->engine);  // 丢弃停止时未处理完的样本。
        reply(emit, ctx, "OK stopped");  // 通过串口确认已停止。
        return true;  // 请求显示停止后的状态。
    }
    if (strcmp(cmd, "debug on") == 0 || strcmp(cmd, "debug off") == 0)  // 判断是打开还是关闭调试日志。
    {
        c->debug = strcmp(cmd, "debug on") == 0;  // 切换串口诊断输出，并通知主循环刷新状态。
        reply(emit, ctx, c->debug ? "OK debug on" : "OK debug off");  // 回应现在生效的调试状态。
        return true;  // 把新调试开关同步给显示任务。
    }
    reply(emit, ctx, "ERROR command unknown; type help for available commands");  // 以上都不匹配时，提示输入 help 查看用法。
    return false;  // 未知命令不改变会话。
}
void practice_control_report_event(const practice_control_t *c, const practice_result_t *r,  // 报告一次已经判分的跟谱事件：错音输出位置，开启调试后还输出起音类型和进度。
                                   practice_emit_fn emit, void *ctx)  // emit 接收输出文字，ctx 由调用者传给该回调。
{
    char out[180];  // 预留错误详情或调试详情的一行文字。
    if (r->feedback == PRACTICE_WRONG)  // 普通模式遇到错音时也需要提示。
    {
        practice_format_error(r, out, sizeof out);  // 把目标音、实际音以及小节号和拍位整理为一行错音提示。
        emit(out, ctx);  // 发出格式化后的错音详情。
    }
    if (c->debug)  // 打开调试后，每个有效事件都可以显示完整信息。
    {
        char expected[8], actual[8];  // 分别容纳目标音名和实奏音名。
        practice_note_name(r->expected.midi, expected, sizeof expected);  // 将谱面要求的编号转换为目标音名。
        practice_note_name(r->actual.midi, actual, sizeof actual);  // 将实际事件的编号转换为实奏音名。
        snprintf(out, sizeof out,  // 开始组装一条调试事件消息。
                 "DEBUG event articulation=%s sample=%" PRIu64  // 首先输出新音或重弹，以及事件的采样时刻。
                 " midi=%d target=%s actual=%s result=%s progress=%zu/%zu%s",  // 随后输出目标、实际、判分和进度字段。
                 r->actual.articulation == PRACTICE_REATTACK ? "REATTACK" : "NEW_NOTE",  // 将事件类型换成人可以读的英文标签。
                 r->actual.sample, r->actual.midi, expected, actual,  // 将实际样本号与两个音名填入格式串。
                 r->feedback == PRACTICE_CORRECT ? "CORRECT" : "WRONG", c->engine.session.position,  // 写出对错和目前已完成的音符数。
                 r->score->count, r->complete ? " COMPLETE" : "");  // 补上总音符数；全曲通过时追加完成标记。
        emit(out, ctx);  // 把这次事件的完整日志回传串口。
    }
}

void practice_control_report_demo(const practice_control_t *c, practice_emit_fn emit, void *ctx)  // 按顺序输出滑奏总分、实际音序，以及每一处错音、漏音或多音。
{
    const sweep_demo_t *d = &c->demo;  // 读取本轮滑奏结果，避免反复访问嵌套结构。
    char out[180];  // 准备输出滑奏统计的一行文字。
    snprintf(out, sizeof out, "DEMO RESULT direction=%s detected=%u/%d errors=%u accuracy=%.1f%% rate=%.2f notes/s",  // 汇总方向、已识别数、错误数、得分和速度。
             sweep_demo_direction_name(d->direction), d->count, SWEEP_NOTE_COUNT, d->errors,  // 填入方向、实际音数以及标准音数 22。
             sweep_demo_accuracy(d), sweep_demo_rate(d));  // 计算序列得分和每秒通过的音符数。
    emit(out, ctx);  // 首先输出整轮统计。
    char sequence[140] = "DEMO NOTES";  // 以固定前缀开始拼接实奏音序。
    for (unsigned i = 0; i < d->count; ++i) {  // 按实际出现的顺序遍历已确认音符。
        char note[8];  // 暂存当前音符的可读名称。
        practice_note_name(d->notes[i], note, sizeof note);  // 将这次记录的 MIDI 编号转换成音名。
        size_t used = strlen(sequence);  // 算出目前已占用的字符串长度。
        snprintf(sequence + used, sizeof sequence - used, " %s", note);  // 只在剩余空间内追加一个音名。
    }
    emit(sequence, ctx);  // 输出整条实奏音序。
    sweep_error_t errors[SWEEP_NOTE_COUNT];  // 为最多 22 个编辑错误预留空间。
    unsigned count = sweep_demo_errors(d, errors);  // 传入错误数组后，评分器还会返回每一个错误的类型和位置。
    for (unsigned i = 0; i < count; ++i) {  // 按弹奏顺序逐项报告对齐后的错误。
        const sweep_error_t *e = &errors[i];  // 取当前要输出的一条错误记录。
        char expected[8], actual[8];  // 为预期音名和实际音名分配临时缓冲。
        practice_note_name(e->expected_midi, expected, sizeof expected);  // 把预期编号写成音名，缺失的位置显示占位符。
        practice_note_name(e->actual_midi, actual, sizeof actual);  // 把实奏编号写成音名。
        const char *kind = e->kind == SWEEP_WRONG ? "WRONG" :  // 如果两个位置都有音但音高不符，标为错音。
                           e->kind == SWEEP_MISSING ? "MISSING" : "EXTRA";  // 单边缺失则按方向标成漏音或多音。
        snprintf(out, sizeof out,  // 拼接这一处错误的位置和音名。
                 "DEMO ERROR type=%s expected_pos=%u actual_pos=%u expected=%s actual=%s",  // 输出字段依次为类型、谱面位置、实奏位置、预期和实际。
                 kind, e->expected_pos, e->actual_pos, expected, actual);  // 把定位数据填入上述字段。
        emit(out, ctx);  // 将此条错误发往串口。
    }
}
