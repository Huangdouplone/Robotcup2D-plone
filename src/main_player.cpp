// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/*
 * 文件：main_player.cpp
 * 作用：球员程序的入口点。负责初始化 SamplePlayer 实例，设置信号处理
 * 程序，并启动客户端与服务器通信。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_player.h"

#include <rcsc/common/basic_client.h>

#include <iostream>
#include <cstdlib> // exit
#include <cerrno> // errno
#include <cstring> // strerror
#include <csignal> // sigaction
#include <cstdio>  // fprintf
#include <execinfo.h> // backtrace, backtrace_symbols_fd
#include <unistd.h> // STDERR_FILENO

namespace {

// Global unique player instance
// 中文：全局唯一的球员实例
SamplePlayer agent;

/*-------------------------------------------------------------------*/
// Signal handler: gracefully exit on SIGINT/SIGTERM/SIGHUP
// 中文：信号处理函数：收到 SIGINT/SIGTERM/SIGHUP 时，优雅退出程序
void
sig_exit_handle( int signo )
{
    std::cerr << "Killed by signal " << signo << ". Exiting..." << std::endl;
    agent.finalize();
    std::exit( EXIT_FAILURE );
}

/*-------------------------------------------------------------------*/
// Crash signal handling: SIGSEGV / SIGFPE / SIGABRT — print stack trace and exit
// 中文：崩溃信号处理: SIGSEGV / SIGFPE / SIGABRT — 打印堆栈并退出
void
sig_crash_handle( int signo )
{
    const char * name = "UNKNOWN";
    if ( signo == SIGSEGV )      name = "SIGSEGV";
    else if ( signo == SIGFPE )  name = "SIGFPE";
    else if ( signo == SIGABRT ) name = "SIGABRT";

    // Print crash info and stack trace
    // 中文：打印崩溃信息和堆栈追踪
    std::fprintf( stderr, "\n[CRASH] Player %d received signal %d (%s) at cycle %d\n",
                  agent.world().self().unum(),
                  signo, name,
                  agent.world().time().cycle() );
    std::fprintf( stderr, "[CRASH] Stack trace:\n" );

    // get and print call stack
    // 中文：获取并打印调用堆栈
    void * trace[32];
    int trace_size = backtrace( trace, 32 );
    backtrace_symbols_fd( trace, trace_size, STDERR_FILENO );

    std::fprintf( stderr, "[CRASH] End of stack trace\n\n" );
    std::fflush( stderr );

    // Re-throw default behavior to generate core dump
    // 中文：重新抛出默认行为以生成 core dump
    std::signal( signo, SIG_DFL );
    std::raise( signo );
}

}

/*-------------------------------------------------------------------*/
// entry point: player mode
// 中文：程序入口：球员运行模式
int
main( int argc, char **argv )
{
    // Register signal handler, ensure graceful exit on interrupt/terminate signal
    // 中文：注册信号处理，确保收到中断/终止信号时优雅退出
    struct sigaction sig_action;
    sig_action.sa_handler = &sig_exit_handle;
    sig_action.sa_flags = 0;
    if ( sigaction( SIGINT, &sig_action , NULL ) != 0
         || sigaction( SIGTERM, &sig_action , NULL ) != 0
         || sigaction( SIGHUP, &sig_action , NULL ) != 0 )
        /*if ( signal(SIGINT, &sigExitHandle) == SIG_ERR
          || signal(SIGTERM, &sigExitHandle) == SIG_ERR
          || signal(SIGHUP, &sigExitHandle) == SIG_ERR )*/
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << ": could not set signal handler: "
                  << std::strerror( errno ) << std::endl;
        std::exit( EXIT_FAILURE );
    }

    // Register crash signal handler for diagnosing SIGSEGV / SIGFPE / SIGABRT
    // 中文：注册崩溃信号处理，以便诊断 SIGSEGV / SIGFPE / SIGABRT
    {
        struct sigaction crash_action;
        crash_action.sa_handler = &sig_crash_handle;
        crash_action.sa_flags = 0;
        sigaction( SIGSEGV, &crash_action, NULL );
        sigaction( SIGFPE,  &crash_action, NULL );
        sigaction( SIGABRT, &crash_action, NULL );
    }

    // Create client communicating with the server
    // 中文：创建与服务器通信的客户端
    rcsc::BasicClient client;

    // Initialize player Agent (incl. command-line parsing, server connection, etc.)
    // 中文：初始化球员 Agent（含命令行参数解析、连接服务器等）
    if ( ! agent.init( &client, argc, argv ) )
    {
        return EXIT_FAILURE;
    }

    /*
      You should add your copyright message here.
     */
    // std::cout << "*****************************************************************\n"
    //           << " This program is modified by <Team Name>\n"
    //           << " Copyright 20xx. <Your name>.\n"
    //           << " <Affiliation>\n"
    //           << " All rights reserved.\n"
    //           << "*****************************************************************\n"
    //           << std::flush;

    /*
      请勿移除以下版权声明！
     */
    std::cout << "*****************************************************************\n"
              << " This program is based on agent2d created by Hidehisa Akiyama.\n"
              << " Copyright 2006 - 2011. Hidehisa Akiyama and Hiroki Shimora.\n"
              << " All rights reserved.\n"
              << "*****************************************************************\n"
              << std::flush;

    // Start the main loop: keep receiving perception, deciding, and sending actions
    // 中文：启动主循环，持续接收感知、决策并发送动作
    client.run( &agent );

    return EXIT_SUCCESS;
}
