#define _XOPEN_SOURCE 600
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdarg.h>

// 从标准输入读取用户输入的一行
// 解析输入行并执行相应的操作
#define MAX_LENGTH_USERINPUT (128)
#define MAX_ARG_COUNT (32)
#define REDSTR(STR)     "\033[31;1m"STR"\033[0m"
#define GREENSTR(STR)   "\033[32;1m"STR"\033[0m"
#define YELLOWSTR(STR)  "\033[33;1m"STR"\033[0m"
#define BLUESTR(STR)    "\033[34;1m"STR"\033[0m"
static int safe_printf(const char *fmt, ...);  // 异步信号安全的printf函数

typedef enum
{
    EMPTY,              // 空输入
    // 内置命令
    // "quit" - 终止shell
    // "jobs" - 列出所有后台作业
    // "bg <pid>" - 发送SIGCONT信号重启后台作业
    // "fg <pid>" - 发送SIGCONT信号重启前台作业
    BUILTIN_QUIT,
    BUILTIN_JOBS,
    BUILTIN_FGCONT,
    BUILTIN_BGCONT,
    // 前台作业，控制流程会等待前台作业完成
    FOREGROUND_JOB,
    // 后台作业，控制流程不等待后台作业完成
    // 以'&'结尾，例如：> /bin/sleep 5 &
    BACKGROUND_JOB
} job_t;

typedef struct USERINPUT_STRUCT
{
    // 当前用户输入的任务类型
    job_t type;  
    int argc;    // 参数数量 
    char *(argv[MAX_ARG_COUNT]); // 参数缓冲区指针
    char buffer[MAX_ARG_COUNT][MAX_LENGTH_USERINPUT];  // 解析后的缓冲区 
    char *raw;     // 原始输入字符串
} userinput_t;

typedef enum
{
    UNKNOWN,    // 未知状态
    FG_RUNNING, // 前台运行
    BG_RUNNING, // 后台运行
    STOPPED,    // 停止
} job_state_t;

static char *JOB_STATE_STR[4] = { "UK", "FG", "BG", "ST" };

typedef struct JOB_TASK_STRUCT
{
    pid_t pid;          // 进程ID
    job_state_t state;  // 作业状态
    char argstr[MAX_LENGTH_USERINPUT];  // 参数字符串
} job_task_t;

#define MAX_NUM_JOBS (64)
job_task_t job_list[MAX_NUM_JOBS];  // 全局作业列表

static int job_add(pid_t pid, job_state_t state, char *argstr);  // 添加作业到列表
static int job_delete(pid_t pid);  // 从列表删除作业
static void job_print();  // 打印所有作业
static void job_init();  // 初始化作业列表
static int job_state(pid_t pid, job_state_t state);  // 更新作业状态

static void parse_userinput(
    const char *input,
    userinput_t *result);  // 解析用户输入字符串
static void evaluate(userinput_t *input);  // 执行用户命令

// SIGCHLD信号处理函数，当子进程终止时调用
static void sigchld_handler(int sig);

// SIGINT(Ctrl-C)和SIGTSTP(Ctrl-Z)信号处理函数
// Ctrl-C时，信号应发送到前台作业组（子进程可能创建子进程）
// Ctrl-Z时，信号应发送到前台作业组
// shell进程和其他后台进程不应被中断
static void sigproxy_handler(int sig);

typedef void (sighandler_t)(int);
sighandler_t *register_sighandler(
    int sig, sighandler_t *handler, int flags)  // 注册信号处理函数
{
    struct sigaction action, old_action;
    action.sa_handler = handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = flags;

    if (sigaction(sig, &action, &old_action) < 0) {
        write(1, "信号错误\n", 13);
        exit(1);
    }

    return old_action.sa_handler;
}

/*  表示SIGCHLD是否已被触发的标志
    用于等待子进程僵尸进程。
    -------------------------------------------
    使用volatile确保内存中原子标志的可见性
    读写全局变量可能涉及多条指令，因此不是原子操作。
    使用sig_atomic_t保证原子性：
    在主流程中写入，在处理器流程中读取；或者：
    在主流程中读取，在处理器流程中写入。
*/
static volatile sig_atomic_t fg_reaped = 1;
static volatile sig_atomic_t fg_pid = -1;

int main()  // shell主程序入口
{
    userinput_t input;
    char input_chars[MAX_LENGTH_USERINPUT];

    // 注册信号处理函数
    // 使用此函数后，此程序只能在*unix系统上运行
    register_sighandler(SIGCHLD, sigchld_handler, SA_RESTART);
    register_sighandler(SIGINT,  sigproxy_handler,  SA_RESTART);
    register_sighandler(SIGTSTP, sigproxy_handler, SA_RESTART);

    job_init();  // 初始化作业列表
    pid_t shell_pid = getpid();

    while (1)  // 主循环
    {
        printf(GREENSTR("[%d] > "), shell_pid);

        // 读取用户输入
        if (fgets(input_chars, MAX_LENGTH_USERINPUT, stdin) == NULL)
        {
            if (feof(stdin))
            {
                printf("\n");
                break;
            }
            clearerr(stdin);
            continue;
        }
        parse_userinput(input_chars, &input);

        if (input.type == EMPTY)  // 空输入处理
        {
            continue;
        }
        else
        {
            evaluate(&input);  // 执行命令
        }
    }
    return 0;
}

static void child_process(userinput_t *input)  // 创建子进程执行外部命令
{
    char *envp[] = { NULL };

    // 在fork之前阻塞信号，以消除父进程(shell)和处理线程之间
    // 对全局资源（作业列表添加/删除）的竞争条件
    // 处理程序在作业被添加到列表后应删除它
    sigset_t mask, prev;
    sigemptyset(&mask);
    sigaddset(&mask, SIGCHLD);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTSTP);
    sigprocmask(SIG_BLOCK, &mask, &prev);  // 阻塞关键信号

    pid_t pid = fork();  // 创建子进程
    if (pid == 0)  // 子进程代码
    {
        // 让子进程成为新的进程组组长，便于父进程按作业组转发信号
        setpgid(0, 0);

        // 新创建的子进程将继承父进程的信号
        // 挂起向量和阻塞向量。
        // 解除阻塞并重置，以防后续execve会fork
        sigprocmask(SIG_SETMASK, &prev, NULL);  // 恢复信号掩码

        
        // 不要在此处触发写时复制
        if (execve(input->argv[0], input->argv, envp) < 0)  // 执行外部命令
        {
            printf(REDSTR("执行%s失败\n"), input->argv[0]);
            exit(-1);
        }
    }
    else if (pid < 0)
    {
        sigprocmask(SIG_SETMASK, &prev, NULL);
        printf(REDSTR("fork失败\n"));
        return;
    }
    else  // 父进程代码
    {
        // 与子进程同样设置进程组，避免父子竞争窗口
        setpgid(pid, pid);

        if (input->type == FOREGROUND_JOB)  // 前台作业处理
        {
            // 临界区
            // 当SIGCHLD被阻塞时，此部分代码在处理程序之前执行
            job_add(pid, FG_RUNNING, input->raw);  // 添加作业到列表

            // fg_pid也是关键的全局变量
            fg_reaped = 0;  // 设置前台作业未回收标志
            fg_pid = pid;  // 设置前台进程ID

            // 解除阻塞 -- 恢复先前的信号阻塞向量
            sigprocmask(SIG_SETMASK, &prev, NULL);

            // 等待处理程序被调用
            while (fg_reaped == 0)  // 等待SIGCHLD处理程序回收前台作业
            {
                sleep(1);
            }
        }
        else if (input->type == BACKGROUND_JOB)  // 后台作业处理
        {
            // 后台作业：直接进入下一次循环
            // 问题：如果后台作业有输出到终端/监视器，会发生什么？
            job_add(pid, BG_RUNNING, input->raw);
            // 断言：后台作业创建时，前台作业应该已被回收
            assert(fg_reaped == 1);
            // 防御性编程：如果断言失败（在release构建中），强制设置状态
            if (fg_reaped != 1) {
                fg_reaped = 1;  // 强制修复状态，防止潜在问题
            }
            sigprocmask(SIG_SETMASK, &prev, NULL);  // 恢复信号掩码
        }
    }
}

static void evaluate(userinput_t *input)  // 根据输入类型执行不同操作
{
    switch (input->type)
    {
    case BUILTIN_QUIT:  // 退出shell
        printf(YELLOWSTR("Shell正在终止...\n"));
        exit(0);
    case BUILTIN_JOBS:  // 显示作业列表
        job_print();
        break;
    case BUILTIN_FGCONT:  // 前台继续作业（未实现）
        break;
    case BUILTIN_BGCONT:  // 后台继续作业（未实现）
        break;
    case FOREGROUND_JOB:  // 前台外部命令
    case BACKGROUND_JOB:  // 后台外部命令
        child_process(input);  // 创建子进程执行
        break;
    default:
        break;
    }
}

// 每当一个子进程终止时，SIGCHLD被发送到父进程
// 默认情况下，该信号被忽略，子进程成为僵尸进程。
// SIGCHLD处理程序也可能在以下情况被调用：
//      收到SIGTSTP、SIGSTOP、SIGTTIN、SIGTTOU来停止
//      收到SIGCONT来恢复
// 但如果设置了信号动作SA_NOCLDSTOP，将忽略停止信号
static void sigchld_handler(int sig)  // SIGCHLD信号处理函数
{
    // 异步信号安全的系统函数可能会设置errno
    // 当返回错误时。例如，waitpid。
    // 因此我们需要将errno保存在栈上并恢复它。
    int _errno = errno;
    int status;

    // waitpid(-1) -- 匹配任何进程
    // 其他子进程可能终止
    // 但最多只有一个SIGCHLD处于挂起状态
    //
    // waitpid - 等待子进程的状态改变：
    //  1.  子进程终止
    //  2.  子进程被信号停止（SIGTSTP）
    //  3.  子进程被信号恢复（CONTINUE）
    // Wait-No-Hang标志以避免等待并立即返回
    pid_t pid = waitpid(-1, &status, WUNTRACED | WNOHANG);  // 非阻塞等待子进程
    while (pid > 0)  // 循环处理所有终止的子进程
    {
        // 当此处理程序被调用时，
        // SIGCHLD未被阻塞。
        // 因此操作全局资源是安全的
        if (pid == fg_pid)  // 如果是前台进程
        {
            fg_reaped = 1;  // 设置前台作业已回收标志
        }

        if (WIFEXITED(status))  // 正常退出
        {
            // 子进程正常退出：exit()或从main()返回
            safe_printf(BLUESTR("[%u] 正常退出\n"), pid);
            job_delete(pid);  // 从作业列表删除
        }

        if (WIFSIGNALED(status))  // 被信号终止
        {
            // 子进程被信号终止：SIGINT
            safe_printf(BLUESTR("[%u] 被信号 %u 终止\n"), pid, WTERMSIG(status));
            job_delete(pid);  // 从作业列表删除
        }

        if (WIFSTOPPED(status))  // 被信号停止
        {
            // 子进程被信号停止
            // 必须取消设置动作SA_NOCLDSTOP
            safe_printf(BLUESTR("[%u] 被信号 %u 停止\n"), pid, WSTOPSIG(status));
            job_state(pid, STOPPED);  // 更新作业状态为停止
        }

        if (WIFCONTINUED(status))  // 被信号恢复
        {
            // 子进程通过传递SIGCONT恢复
            // 必须取消设置动作SA_NOCLDSTOP
            safe_printf(BLUESTR("[%u] 被SIGCONT恢复\n"), pid);
        }

        // 在处理程序执行期间，SIGCHLD的传递被阻塞
        // 除非在sigaction()中设置SA_NODEFER
        // 如果再次生成SIGCHLD，它将被标记为挂起
        // 并在**处理程序返回时**传递
        pid = waitpid(-1, &status, WUNTRACED | WNOHANG);  // 继续等待其他子进程
    }

    // 如果此时另一个子进程退出，向shell发送SIGCHLD
    // shell将至少有一个挂起的SIGCHLD
    // 因此至少会有另一个处理程序调用来回收。

    // 恢复errno
    errno = _errno;
}

// SIGINT/SIGTSTP应在fg_pid有效后调用
static void sigproxy_handler(int sig)  // 信号转发处理函数
{
    int _errno = errno;
    // 将SIGINT/SIGTSTP代理到前台进程组：
    // 前台作业可能会创建子进程。
    // 这些进程都由前台作业pid分组
    if (fg_pid > 0)  // 如果有前台进程
    {
        // 子进程被SIGINT终止或被SIGINT停止后
        // waitpid将捕获
        killpg(fg_pid, sig);  // 发送信号到整个进程组
    }
    errno = _errno;
}

// 初始化作业列表
static void job_init()  // 初始化作业列表
{
    for (int i = 0; i < MAX_NUM_JOBS; ++ i)  // 遍历所有作业槽
    {
        job_list[i].state = UNKNOWN;  // 设置状态为未知
        job_list[i].pid = -1;  // 设置PID为无效值
        memset(job_list[i].argstr, '\0', sizeof(job_list[i].argstr));  // 清空参数字符串
    }
}

// 将新的pid插入后台作业列表
static int job_add(pid_t pid, job_state_t state, char *argstr)  // 添加作业
{
    if (pid == -1)  // 无效PID检查
    {
        return -1;
    }
    
    for (int i = 0; i < MAX_NUM_JOBS; ++i)  // 寻找空闲槽位
    {
        if (job_list[i].state == UNKNOWN)  // 找到空闲位置
        {
            // 插入到此作业
            job_list[i].pid = pid;  // 设置PID
            job_list[i].state = state;  // 设置状态
            if (argstr != NULL)
            {
                strncpy(job_list[i].argstr, argstr, sizeof(job_list[i].argstr) - 1);  // 复制参数字符串
                job_list[i].argstr[sizeof(job_list[i].argstr) - 1] = '\0';
            }
            return 1;  // 成功添加
        }
    }

    printf(REDSTR("job_add::新作业没有空闲位置\n"));  // 无空闲槽
    return 0;
}

// 从后台作业列表中删除现有的pid
static int job_delete(pid_t pid)  // 删除作业
{
    if (pid == -1)  // 无效PID检查
    {
        return -1;
    }

    for (int i = 0; i < MAX_NUM_JOBS; ++ i)  // 查找指定PID的作业
    {
        if (job_list[i].pid == pid)  // 找到匹配的作业
        {
            job_list[i].pid = 0;  // 重置PID
            job_list[i].state = UNKNOWN;  // 设置状态为未知
            memset(job_list[i].argstr, '\0', sizeof(job_list[i].argstr));  // 清空参数字符串
            return 1;  // 成功删除
        }
    }

    printf(REDSTR("job_delete::在作业列表中未找到pid {%d}\n"), pid);  // 未找到作业
    return 0;
}

// 设置作业列表中现有pid的状态
static int job_state(pid_t pid, job_state_t state)  // 更新作业状态
{
    if (pid == -1)  // 无效PID检查
    {
        return -1;
    }

    for (int i = 0; i < MAX_NUM_JOBS; ++ i)  // 查找指定PID的作业
    {
        if (job_list[i].pid == pid)  // 找到匹配的作业
        {
            // 注意：PID保持不变，仅更新状态字段
            // PID是作业的唯一标识符，在作业生命周期内不应改变
            job_list[i].state = state;  // 更新状态
            return 1;  // 成功更新
        }
    }

    printf(REDSTR("job_state::在作业列表中未找到pid {%d}\n"), pid);  // 未找到作业
    return 0;
}

// 打印作业列表内容
static void job_print()  // 打印所有作业
{
    for (int i = 0; i < MAX_NUM_JOBS; ++ i)  // 遍历所有作业
    {
        if (job_list[i].state == UNKNOWN)  // 跳过空槽位
        {
            continue;
        }
        printf("[%d]\t%s\t%s\n",  // 打印作业信息
            job_list[i].pid,
            JOB_STATE_STR[job_list[i].state],
            job_list[i].argstr);
    }
}

// 解析用户输入
static void parse_userinput(
    const char *input, 
    userinput_t *result)  // 解析用户输入
{
    if (result == NULL)  // 结果指针检查
    {
        printf(REDSTR("获取用户输入解析结果空间失败\n"));
        exit(-1);
    }
    
    // 默认值为空
    result->type = EMPTY;
    result->argc = 0;
    result->raw = NULL;
    memset(result->argv, 0, sizeof(result->argv));
    memset(result->buffer, 0, sizeof(result->buffer));
    if (input == NULL || *input == '\0')  // 空输入检查
    {
        return;
    }
    result->raw = (char *)input;

    // 前一个字符
    int p = -1;

    // 首先计算argv的大小
    for (int i = 0; i < MAX_LENGTH_USERINPUT; ++ i)  // 遍历输入字符串
    {
        if (input[i] == '\0' || input[i] == '\n')  // 字符串结束
            break;

        if (input[i] != ' ' && (p == -1 || input[p] == ' '))  // 单词开始位置
        {
            if (result->argc >= (MAX_ARG_COUNT - 1))
            {
                printf(REDSTR("参数数量超过上限 %d\n"), MAX_ARG_COUNT - 1);
                result->type = EMPTY;
                result->argc = 0;
                return;
            }
            result->argc += 1;  // 增加参数计数
        }
        p = i;  // 更新前一个字符索引
    }

    // 当前解析的参数字符
    int j = 0, w = 0;
    p = -1;
    for (int i = 0; i < MAX_LENGTH_USERINPUT; ++ i)  // 第二次遍历，提取参数
    {
        if ((input[i] == ' ' || input[i] == '\0' || input[i] == '\n') && 
            (p != -1 && input[p] != ' '))  // 单词结束位置
        {
            if (j >= (MAX_ARG_COUNT - 1))
            {
                result->type = EMPTY;
                result->argc = 0;
                return;
            }
            strncpy(result->buffer[j], &input[w], i - w);  // 复制单词到缓冲区
            result->buffer[j][i - w] = '\0';  // 添加字符串终止符
            result->argv[j] = result->buffer[j];  // 设置argv指针
            
            // 重置到下一个单词
            j += 1;  // 增加缓冲区索引
        }
        else if (input[i] != ' ' && (p == -1 || input[p] == ' '))  // 单词开始位置
        {
            w = i;  // 记录单词开始位置
        }

        // 转到下一个输入字符
        p = i;  // 更新前一个字符索引
        
        if (input[i] == '\0' || input[i] == '\n')  // 字符串结束
        {
            break;
        }
    }
    if (j < MAX_ARG_COUNT)
    {
        result->argv[j] = NULL;
    }

    if (result->argc >= 2 &&
        strcmp(result->buffer[result->argc - 1], "&") == 0)  // 检查是否为后台作业
    {
        result->type = BACKGROUND_JOB;  // 设置类型为后台作业
        result->argv[result->argc - 1] = NULL;  // 移除'&'参数
        result->argc -= 1;  // 参数计数减1
    }
    else if (result->argc >= 1)  // 非空输入
    {
        result->type = FOREGROUND_JOB;  // 默认为前台作业
    }

    if (result->argc == 1)  // 单个参数命令
    {
        if (strcmp(result->buffer[0], "quit") == 0)  // 退出命令
        {
            result->type = BUILTIN_QUIT;
        }
        else if (strcmp(result->buffer[0], "jobs") == 0)  // 作业列表命令
        {
            result->type = BUILTIN_JOBS;
        }
    }
    else if (result->argc == 2)  // 两个参数命令
    {
        if (strcmp(result->buffer[0], "fg") == 0)  // 前台继续命令
        {
            result->type = BUILTIN_FGCONT;
        }
        else if (strcmp(result->buffer[0], "bg") == 0)  // 后台继续命令
        {
            result->type = BUILTIN_BGCONT;
        }
    }
}

// 异步信号安全的printf：仅支持%s和%u
static int convert_unsigned(unsigned u, char *buf)  // 无符号整数转字符串
{
    int len = 0, is_leading_zero = 1;
    unsigned b = 1000000000, t = 0;
    while (b > 0)  // 逐位处理
    {
        t = u / b;  // 获取当前位数
        u = u - t * b;  // 更新剩余数值
        if (t != 0 || b == 10)  // 判断是否需要显示前导零
        {
            is_leading_zero = 0;
        }
        if (t != 0 || is_leading_zero == 0)  // 有效数字或非前导零
        {
            buf[len] = t + '0';  // 转换为ASCII字符
            len += 1;  // 增加长度
        }
        b = b / 10;  // 移动到下一位
    }
    return len;  // 返回字符串长度
}

static int safe_printf(const char *fmt, ...)  // 异步信号安全的printf
{
    va_list argp;
    va_start(argp, fmt);  // 初始化可变参数列表

    // 2个指针：
    // i用于扫描格式字符串
    // j用于写入标准输出
    // 在每次循环中写入：(1) fmt中的字符串；(2) fmt中的转义符
    int i = 0, j = 0;
    int start = 0, len = 0;
    while (fmt[i] != '\0')  // 遍历格式字符串
    {
        // 处理格式字符
        if (fmt[i] == '%')  // 找到格式说明符
        {
            switch (fmt[i + 1])
            {
            // 字符串格式
            case 's':
                // 写入fmt中先前的字符串
                write(STDOUT_FILENO, &fmt[start], i - start);
                // 写入参数中的字符串
                char *str = va_arg(argp, char *);  // 获取字符串参数
                len = strlen(str);  // 计算字符串长度
                write(STDOUT_FILENO, str, len);  // 写入字符串
                // 重置指针
                i += 2;  // 跳过格式说明符
                start = i;  // 更新起始位置
                j += len;  // 更新输出长度
                break;

            // 无符号格式
            case 'u':
                // 写入fmt中先前的字符串
                write(STDOUT_FILENO, &fmt[start], i - start);
                // 写入参数中的无符号数
                char buf[11];  // 足够存储32位无符号整数
                unsigned u = va_arg(argp, unsigned);  // 获取无符号整数参数
                len = convert_unsigned(u, buf);  // 转换整数为字符串
                write(STDOUT_FILENO, buf, len);  // 写入数字字符串
                // 重置指针
                i += 2;  // 跳过格式说明符
                start = i;  // 更新起始位置
                j += len;  // 更新输出长度
                break;
            
            default:
                // 类似于继续
                i += 1;  // 跳过%
                j += 1;  // 增加输出长度
                break;
            }
        }
        else  // 普通字符
        {
            i += 1;  // 移动指针
            j += 1;  // 增加输出长度
        }
    }
    // 打印尾随字符串
    if (i - start > 0)  // 检查是否有剩余字符
    {
        write(STDOUT_FILENO, &fmt[start], i - start);  // 写入剩余字符串
    }

    va_end(argp);  // 清理可变参数列表
    return j;  // 返回输出字符数
}
