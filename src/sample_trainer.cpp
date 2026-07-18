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
 * 文件：sample_trainer.cpp
 * 作用：实现训练器（Trainer）运行模式的具体行为，用于自动摆球、换人、
 *   体能恢复等训练场景。
 * 所属子系统：trainer 模式（多数为备用/历史代码，但结构需可读）。
 * 关键类/函数：SampleTrainer（继承 rcsc::TrainerAgent）。
 *   - initImpl()：初始化（解析命令行参数）。
 *   - actionImpl()：每个训练周期的主决策（当前默认执行 doKeepaway()）。
 *   - sampleAction()/recoverForever()/doSubstitute()/doKeepaway()：各类训练示例动作。
 * 关键设计点：训练器通过本地 GlobalWorldModel（world()）获取全场信息——它
 *   属于被允许的全知实体（教练/训练器模式），与球员去中心化不同。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "sample_trainer.h"

#include <rcsc/trainer/trainer_command.h>
#include <rcsc/trainer/trainer_config.h>
#include <rcsc/coach/global_world_model.h>
#include <rcsc/common/basic_client.h>
#include <rcsc/common/player_param.h>
#include <rcsc/common/player_type.h>
#include <rcsc/common/server_param.h>
#include <rcsc/param/param_map.h>
#include <rcsc/param/cmd_line_parser.h>
#include <rcsc/random.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 构造函数：初始化基类 TrainerAgent。
 */
SampleTrainer::SampleTrainer()
    : TrainerAgent()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 析构函数：本类不持有需释放的资源，函数体为空。
 */
SampleTrainer::~SampleTrainer()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 初始化实现：调用基类初始化并解析命令行参数。
  \param cmd_parser 命令行参数解析器。
  \return 初始化成功返回 true，否则返回 false。
 */
bool
SampleTrainer::initImpl( CmdLineParser & cmd_parser )
{
    bool result = TrainerAgent::initImpl( cmd_parser );

#if 0
    ParamMap my_params;

    std::string formation_conf;
    my_map.add()
        ( &conf_path, "fconf" )
        ;

    cmd_parser.parse( my_params );
#endif

    if ( cmd_parser.failed() )
    {
        std::cerr << "coach: ***WARNING*** detected unsupported options: ";
        cmd_parser.print( std::cerr );
        std::cerr << std::endl;
    }

    if ( ! result )
    {
        return false;
    }

    //////////////////////////////////////////////////////////////////
    // Add your initialization code here.
    // 中文：在此处添加你的初始化代码。
    //////////////////////////////////////////////////////////////////

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每个训练周期的主决策函数。
 */
void
SampleTrainer::actionImpl()
{
    // if left team name not yet received (conn/init incomplete), send team name first
    // 中文：若尚未收到左队队名（连接/初始化未完成），先发送队名
    if ( world().teamNameLeft().empty() )
    {
        doTeamNames();
        return;
    }

    //////////////////////////////////////////////////////////////////
    // Add your training logic here.
    // 中文：在此处添加你的训练逻辑。

    // sampleAction();     // example: ball placement and interception drill
    // 中文：sampleAction();     // 示例：摆球与拦截训练
    // recoverForever();   // example: keep recovering stamina
    // 中文：recoverForever();   // 示例：持续恢复体能
    // doSubstitute();     // example: substitute / change player type
    // 中文：doSubstitute();     // 示例：换人/更换球员类型
    doKeepaway();
    // Current default: run keepaway training
    // 中文：当前默认：执行 keepaway 训练
}

/*-------------------------------------------------------------------*/
/*!
  \brief 训练示例：摆球让球员练习截球（拦截）。
 */
void
SampleTrainer::sampleAction()
{
    // Example training: for testing ball intercept action.
    // 中文：示例训练：用于测试球的拦截（截球）动作。

    static int s_state = 0;
    static int s_wait_counter = 0;

    static Vector2D s_last_player_move_pos;

    // Once a player that can kick the ball appears, enter state 1
    // 中文：一旦有可踢球的球员出现，进入状态 1
    if ( world().existKickablePlayer() )
    {
        s_state = 1;
    }

    switch ( s_state ) {
    case 0:
        // idle, no action needed
        // 中文：空闲，无需操作
        break;
    case 1:
        // A kickable left-team player exists
        // 中文：存在可踢球的左队球员

        // Recover stamina
        // 中文：恢复体力
        doRecover();
        // Move ball to field center
        // 中文：将球移到场地中心
        doMoveBall( Vector2D( 0.0, 0.0 ),
                    Vector2D( 0.0, 0.0 ) );
        // Switch play mode to PlayOn
        // 中文：将比赛模式切换为 PlayOn（正常进行）
        doChangeMode( PM_PlayOn );
        {
            // Move player to random point
            // 中文：将球员移动到随机点
            UniformReal uni01( 0.0, 1.0 );
            Vector2D move_pos
                = Vector2D::polar2vector( 15.0, //20.0,
                                          AngleDeg( 360.0 * uni01() ) );
            s_last_player_move_pos = move_pos;

            doMovePlayer( config().teamName(),
                          1,
                          // Player number
                          // 中文：球员号码
                          move_pos,
                          move_pos.th() - 180.0 );
        }
        // Change player type (rotate among configured types)
        // 中文：更换球员类型（在已配置的类型间轮换）
        {
            static int type = 0;
            doChangePlayerType( world().teamNameLeft(), 1, type );
            type = ( type + 1 ) % PlayerParam::i().playerTypes();
        }

        doSay( "move player" );
        s_state = 2;
        std::cout << "trainer: actionImpl init episode." << std::endl;
        break;
    case 2:
        ++s_wait_counter;
        if ( s_wait_counter > 3
             && ! world().playersLeft().empty() )
        {
            // apply random velocity to ball to start rolling
            // 中文：给球施加一个随机速度，开始滚动
            //UniformReal uni_spd( 2.7, 3.0 );
            //UniformReal uni_spd( 2.5, 3.0 );
            UniformReal uni_spd( 2.3, 2.7 );
            //UniformReal uni_ang( -50.0, 50.0 );
            UniformReal uni_ang( -10.0, 10.0 );
            Vector2D velocity
                = Vector2D::polar2vector( uni_spd(),
                                          s_last_player_move_pos.th()
                                          + uni_ang() );
            doMoveBall( Vector2D( 0.0, 0.0 ),
                        velocity );
            s_state = 0;
            s_wait_counter = 0;
            std::cout << "trainer: actionImpl start ball" << std::endl;
        }
        break;

    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 训练示例：周期性恢复左队球员体力。
 */
void
SampleTrainer::recoverForever()
{
    if ( world().playersLeft().empty() )
    {
        return;
    }

    // Recover stamina once every 50 cycles, when match not paused
    // 中文：每 50 个周期、且比赛未暂停时，恢复一次体力
    if ( world().time().stopped() == 0
         && world().time().cycle() % 50 == 0 )
    {
        // Recover stamina
        // 中文：恢复体力
        doRecover();
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 训练示例：在暂停后更换左队 1 号球员的球员类型（换人/换型）。
 */
void
SampleTrainer::doSubstitute()
{
    // Swap starting formation once, only after kickoff and 10 paused cycles
    // 中文：仅在比赛开始、且暂停累计达到 10 周期后才执行一次首发换型
    static bool s_substitute = false;
    if ( ! s_substitute
         && world().time().cycle() == 0
         && world().time().stopped() >= 10 )
    {
        std::cerr << "trainer " << world().time() << " team name = "
                  << world().teamNameLeft()
                  << std::endl;

        if ( ! world().teamNameLeft().empty() )
        {
            // Randomly pick a player type to switch to.
            // 中文：随机选取一种球员类型进行更换
            UniformSmallInt uni( 0, PlayerParam::i().ptMax() );
            doChangePlayerType( world().teamNameLeft(),
                                1,
                                uni() );

            s_substitute = true;
        }
    }

    // Then rotate player 1's type every 100 cycles
    // 中文：之后每 100 个周期轮换一次 1 号球员的类型
    if ( world().time().stopped() == 0
         && world().time().cycle() % 100 == 1
         && ! world().teamNameLeft().empty() )
    {
        static int type = 0;
        doChangePlayerType( world().teamNameLeft(), 1, type );
        type = ( type + 1 ) % PlayerParam::i().playerTypes();
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 训练示例：keepaway（抢圈/控球）训练，目前仅打印训练时间提示。
 */
void
SampleTrainer::doKeepaway()
{
    // Output a hint message when training set time is reached
    // 中文：当到达训练设定时间时，输出一条提示信息
    if ( world().trainingTime() == world().time() )
    {
        std::cerr << "trainer: "
                  << world().time()
                  << " keepaway training time." << std::endl;
    }

}
