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
 * 文件：main_trainer.cpp
 * 作用：训练员程序的入口点。负责初始化 SampleTrainer 实例，设置信号处理
 * 程序，并启动客户端与服务器通信。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_trainer.h"

#include <rcsc/common/basic_client.h>

#include <iostream>
#include <cstdlib> // exit
#include <cerrno> // errno
#include <cstring> // strerror
#include <csignal> // sigaction

namespace {

// Global unique trainer instance
// 中文：全局唯一的训练器实例
SampleTrainer agent;

/*-------------------------------------------------------------------*/
// Signal handler: gracefully exit on SIGINT/SIGTERM/SIGHUP
// 中文：信号处理函数：收到 SIGINT/SIGTERM/SIGHUP 时，优雅退出程序
void
sig_exit_handle( int )
{
    std::cerr << "Killed. Exiting trainer..." << std::endl;
    agent.finalize();
    std::exit( EXIT_FAILURE );
}

}


/*-------------------------------------------------------------------*/
// entry point: trainer mode
// 中文：程序入口：训练器运行模式
int
main( int argc, char ** argv )
{
    // Register signal handler, ensure graceful exit on interrupt/terminate signal
    // 中文：注册信号处理，确保收到中断/终止信号时优雅退出
    struct sigaction sig_action ;
    sig_action.sa_handler = &sig_exit_handle ;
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

    // Create client communicating with the server
    // 中文：创建与服务器通信的客户端
    rcsc::BasicClient client;

    // Initialize trainer Agent (incl. command-line parsing, server connection, etc.)
    // 中文：初始化训练器 Agent（含命令行参数解析、连接服务器等）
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
              << " Copyright 2006 - 2010. Hidehisa Akiyama.\n"
              << " National Institute of Advanced Industrial Science and Technology\n"
              << " All rights reserved.\n"
              << "*****************************************************************\n"
              << std::flush;

    // Start the main loop: keep receiving perception, deciding, and sending actions
    // 中文：启动主循环，持续接收感知、决策并发送动作
    client.run( &agent );

    return EXIT_SUCCESS;
}
