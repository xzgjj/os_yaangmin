#!/usr/bin/env python3
"""
增强型BST调试脚本，支持内存检查
"""

import subprocess
import os
import sys
import time
import argparse
from pathlib import Path

class Color:
    """终端输出的ANSI颜色代码"""
    HEADER = '\033[95m'
    BLUE = '\033[94m'
    CYAN = '\033[96m'
    GREEN = '\033[92m'
    YELLOW = '\033[93m'
    RED = '\033[91m'
    BOLD = '\033[1m'
    UNDERLINE = '\033[4m'
    END = '\033[0m'
    

def print_header(text):
    """打印格式化的标题"""
    print(f"\n{Color.BOLD}{Color.CYAN}{'='*80}{Color.END}")
    print(f"{Color.BOLD}{Color.CYAN}{text.center(80)}{Color.END}")
    print(f"{Color.BOLD}{Color.CYAN}{'='*80}{Color.END}")

def print_success(text):
    """打印成功消息"""
    print(f"{Color.GREEN}✓ {text}{Color.END}")

def print_error(text):
    """打印错误消息"""
    print(f"{Color.RED}✗ {text}{Color.END}")

def print_warning(text):
    """打印警告消息"""
    print(f"{Color.YELLOW}⚠ {text}{Color.END}")

def print_info(text):
    """打印信息消息"""
    print(f"{Color.BLUE}ℹ {text}{Color.END}")

def run_command(cmd, description, check=True, capture=True):
    """运行命令并处理输出"""
    print_header(description)
    print(f"{Color.BOLD}命令:{Color.END} {cmd}")

    try:
        if capture:
            result = subprocess.run(cmd, shell=True, capture_output=True, text=True)
        else:
            result = subprocess.run(cmd, shell=True, text=True)
            return True

        if result.stdout:
            print(f"{Color.BOLD}输出:{Color.END}")
            print(result.stdout)

        if result.stderr:
            print(f"{Color.BOLD}错误:{Color.END}")
            print(result.stderr)

        if check and result.returncode != 0:
            print_error(f"命令执行失败，退出码: {result.returncode}")
            return False

        return result.returncode == 0

    except Exception as e:
        print_error(f"运行命令时出错: {e}")
        return False

def check_dependencies():
    """检查所需工具是否可用"""
    print_header("检查依赖工具")

    tools = {
        'gcc': 'gcc --version',
        'gdb': 'gdb --version',
        'make': 'make --version',
        'valgrind': 'valgrind --version',
    }

    missing = []
    for tool, cmd in tools.items():
        try:
            subprocess.run(cmd, shell=True, capture_output=True, check=False)
            print_success(f"{tool} 可用")
        except:
            print_warning(f"{tool} 不可用")
            missing.append(tool)

    return missing

def compile_with_make(target="debug"):
    """使用Makefile编译"""
    print_info(f"编译目标: {target}")

    # 先清理
    if not run_command("make clean", "清理之前的构建", check=False):
        print_warning("清理失败或无需清理")

    # 构建指定目标
    if target == "debug":
        return run_command("make debug", "构建调试版本")
    elif target == "asan":
        return run_command("make asan", "构建地址消毒器版本")
    elif target == "ubsan":
        return run_command("make ubsan", "构建未定义行为消毒器版本")
    elif target == "debug_full":
        return run_command("make debug_full", "构建完整调试符号版本")
    elif target == "all_san":
        return run_command("make all_san", "构建所有消毒器版本")
    else:
        return run_command(f"make {target}", f"构建目标: {target}")

def run_tests(build_type="debug"):
    """运行测试程序"""
    if build_type == "asan":
        return run_command("make run_asan", "运行地址消毒器测试", check=False)
    elif build_type == "ubsan":
        return run_command("make run_ubsan", "运行未定义行为消毒器测试", check=False)
    else:
        return run_command("make run", "运行测试", check=False)

def start_gdb_session(build_type="debug", gdb_script=None):
    """启动GDB调试会话"""
    print_header("启动GDB调试会话")

    # 检查可执行文件是否存在
    if not os.path.exists("bst_test"):
        print_error("可执行文件 'bst_test' 未找到。请先编译。")
        return False

    # 创建GDB初始化命令
    gdb_init_commands = """
set pagination off
set print pretty on
set disassembly-flavor intel

# 自定义BST调试命令
define bst_help
  echo BST调试命令:\\n
  echo   bst_break_all   - 在所有BST函数上设置断点
  echo   bst_watch_root  - 监视root指针变化
  echo   bst_print_tree  - 打印树结构（如果可用）
  echo   bst_stats       - 显示BST统计信息
end

define bst_break_all
  break bst_insert
  break bst_delete
  break bst_search
  break bst_inorder
  echo 已设置BST函数断点
end

define bst_watch_root
  watch root
  echo 正在监视root指针
end

# 内存检查意识
echo ========================================
echo 调试环境: {}
echo ========================================
echo
echo 注意：此构建包含：
""".format(build_type.upper())

    if build_type == "asan":
        gdb_init_commands += """echo   • 地址消毒器（内存错误）
echo   • 如果可用，使用 'asan' 命令
"""
    elif build_type == "ubsan":
        gdb_init_commands += """echo   • 未定义行为消毒器
echo   • 将在运行时捕获未定义行为
"""

    gdb_init_commands += """
echo
echo 输入 'bst_help' 获取BST特定命令
echo 输入 'start' 开始调试
"""

    # 写入GDB初始化文件
    with open("gdb_init.txt", "w") as f:
        f.write(gdb_init_commands)

    # 如果提供了自定义GDB脚本，追加它
    if gdb_script and os.path.exists(gdb_script):
        with open(gdb_script, "r") as f:
            custom_commands = f.read()
        with open("gdb_init.txt", "a") as f:
            f.write("\n" + custom_commands)

    # 启动GDB
    gdb_cmd = f"gdb -x gdb_init.txt ./bst_test"

    print_info("GDB命令已从 gdb_init.txt 加载")
    print_info("输入 'continue' 或 'c' 运行程序")
    print_info("输入 'quit' 或 'q' 退出GDB")

    try:
        subprocess.run(gdb_cmd, shell=True)
        return True
    except KeyboardInterrupt:
        print_warning("GDB会话被用户中断")
        return True
    except Exception as e:
        print_error(f"启动GDB失败: {e}")
        return False
    finally:
        # 清理
        if os.path.exists("gdb_init.txt"):
            os.remove("gdb_init.txt")

def run_valgrind_check():
    """运行Valgrind内存检查"""
    print_header("运行Valgrind内存检查")

    if not os.path.exists("bst_test"):
        print_error("可执行文件未找到。请先编译。")
        return False

    valgrind_cmd = "valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --verbose ./bst_test"

    return run_command(valgrind_cmd, "Valgrind内存分析", check=False, capture=False)

def generate_debug_report():
    """生成调试报告"""
    print_header("生成调试报告")

    report_file = "debug_report.md"
    timestamp = time.strftime("%Y-%m-%d %H:%M:%S")

    report_content = f"""# BST调试报告
生成时间: {timestamp}

## 环境信息
- 工作目录: {os.getcwd()}
- Python版本: {sys.version}

## 文件列表
"""

    # 列出源文件
    source_files = ["../malloc/bst.c", "test_bst.c", "../common/convert.c"]
    for file in source_files:
        if os.path.exists(file):
            size = os.path.getsize(file)
            report_content += f"- `{file}` ({size} 字节)\n"
        else:
            report_content += f"- `{file}` (缺失)\n"

    # 检查可执行文件
    if os.path.exists("bst_test"):
        report_content += f"\n## 可执行文件\n- `bst_test` 存在\n"
    else:
        report_content += f"\n## 可执行文件\n- `bst_test` 未找到\n"

    with open(report_file, "w") as f:
        f.write(report_content)

    print_success(f"调试报告已保存到 {report_file}")
    return True

def main():
    """主函数"""
    parser = argparse.ArgumentParser(description="增强型BST调试工具")
    parser.add_argument("--build", choices=["debug", "asan", "ubsan", "debug_full", "all_san"],
                       default="debug", help="构建类型")
    parser.add_argument("--run", action="store_true", help="构建后运行测试")
    parser.add_argument("--gdb", action="store_true", help="构建后启动GDB")
    parser.add_argument("--valgrind", action="store_true", help="运行Valgrind检查")
    parser.add_argument("--report", action="store_true", help="生成调试报告")
    parser.add_argument("--gdb-script", help="要加载的自定义GDB脚本")
    parser.add_argument("--check-deps", action="store_true", help="仅检查依赖")

    args = parser.parse_args()

    print_header("BST增强调试环境")
    print_info(f"工作目录: {os.getcwd()}")

    # 检查依赖
    missing = check_dependencies()
    if args.check_deps:
        if missing:
            print_warning(f"缺失的工具: {', '.join(missing)}")
        return 0

    # 如果需要，切换到测试目录
    if not os.path.exists("test_bst.c") and os.path.exists("test/test_bst.c"):
        os.chdir("test")
        print_info(f"切换到测试目录: {os.getcwd()}")

    # 如果需要，生成报告
    if args.report:
        generate_debug_report()

    # 编译
    if not compile_with_make(args.build):
        print_error("编译失败！")
        return 1

    # 如果需要，运行测试
    if args.run:
        run_tests(args.build)

    # 如果需要，运行Valgrind检查
    if args.valgrind:
        run_valgrind_check()

    # 如果需要，启动GDB会话
    if args.gdb:
        start_gdb_session(args.build, args.gdb_script)

    print_header("调试会话完成")
    print_success("所有请求的操作已完成")

    # 显示摘要
    print_info(f"构建类型: {args.build}")
    if os.path.exists("bst_test"):
        size = os.path.getsize("bst_test")
        print_info(f"可执行文件大小: {size} 字节")

    return 0

if __name__ == "__main__":
    sys.exit(main())




























