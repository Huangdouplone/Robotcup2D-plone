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
 * 文件：sample_player.cpp
 * 作用：SamplePlayer 类的实现，是本队每位球员“智能”的总入口与主循环。
 *       每个仿真周期 agent 被 tick，最终调用 actionImpl() 完成感知→决策→动作。
 * 所属子系统：球员决策主循环（agent 层 / PlayerAgent 子类）。
 * 关键类/函数/数据结构：
 *   - SamplePlayer：球员智能体（见同名 .h）。
 *   - actionImpl()：每周期主决策，串起“更新阵型/分析器 → 预处理 → 创建并执行角色”。
 *   - doPreprocess() / doShoot() / doForceKick() / doHeardPassReceive()：主决策前的
 *     特殊处理分支。
 *   - createFieldEvaluator() / createActionGenerator()：构造态势评估与动作生成组件。
 * 关键设计点：
 *   - 去中心化：所有场上信息只来自本地 WorldModel（world() / wm），不使用任何
 *     “全知”全局单例（Ball::i()、WorldModel::i()、Self::i() 等）。
 *   - 决策五层（自顶向下）：
 *       Strategy/Formation（阵型）→ TacticalContext/Role（战术角色，9 种）→
 *       7 场上角色 + 门将 → chain_action / bhv_*（行为）→ Body_*（rcsc 底层动作原语）。
 *   - 仅允许使用的全局只读单例：ServerParam::i()、Strategy::i()、PlayerParam::i()、
 *     PlayerTypeSet::i()、ActionChainHolder::i()。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_player.h"

#include "strategy.h"
#include "tactical_helpers.h"
#include "field_analyzer.h"
// WrightEagle fusion Phase 4.1/4.2 modules — EXPERIMENTAL, disabled by default.
// 中文：WrightEagle 融合 Phase 4.1/4.2 模块——实验态，默认关闭。
// Audit 2026-08-05: ParamEngine::current() had ZERO consumers ("fake
// activation"). A2 (2026-08-16) wired three macro-gated consumers:
//   - sample_field_evaluator.cpp: shoot-distance threshold (22.0 default)
//   - tactical_context.cpp: press_dist modulation (neutral ratio at 8.0)
//   - tactical_context.cpp: aggression blend (neutral at 0.5)
// Default build stays behavior-identical; enable for A/B runs with:
// 中文：2026-08-05 审计曾为零消费端（"假生效"）。A2（2026-08-16）已接入三个
// 宏门控消费端：评估器射门距离门槛、tactical_context 的逼抢距离调制与
// 激进度混合。默认构建行为不变；A/B 验证时开启：
//   make CPPFLAGS="-DFM_ENABLE_OPPONENT_ADAPTATION"
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
#include "opponent_model.h"
#include "param_engine.h"
#endif

#include "action_chain_holder.h"
#include "sample_field_evaluator.h"

#include "soccer_role.h"

#include <stdexcept>
// for try-catch exception handling
// 中文：用于 try-catch 异常处理

#include "sample_communication.h"
#include "keepaway_communication.h"

#include "bhv_penalty_kick.h"
#include "bhv_set_play.h"
#include "bhv_set_play_kick_in.h"
#include "bhv_set_play_indirect_free_kick.h"

#include "bhv_custom_before_kick_off.h"
#include "bhv_strict_check_shoot.h"

#include "view_tactical.h"

#include "intention_receive.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/bhv_emergency.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/neck_scan_field.h>
#include "neck_offensive_intercept_neck.h"
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/view_synch.h>

#include <rcsc/formation/formation.h>
#include <rcsc/action/kick_table.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/say_message_builder.h>
#include <rcsc/player/audio_sensor.h>
#include <rcsc/player/freeform_parser.h>

#include <rcsc/common/basic_client.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/player_param.h>
#include <rcsc/common/audio_memory.h>
#include <rcsc/common/say_message_parser.h>
#include <rcsc/common/free_message_parser.h>

#include <rcsc/param/param_map.h>
#include <rcsc/param/cmd_line_parser.h>

#include <iostream>
#include <sstream>
#include <string>
#include <cstdlib>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  SamplePlayer 构造函数
  功能：初始化球员智能体的各项成员。
  关键步骤：
    1. 创建 AudioMemory（听觉记忆）并挂到本地 WorldModel，用于解析队友的 say 语音消息；
    2. 注册一系列 SayMessageParser（球 / 传球 / 拦截 / 门将 / 越位线 / 防守线 /
       等待 / 要球 / 盘带 / 体力等消息解析器），把听到的语音转成本地 wm 中的结构化信息；
    3. 设置 FreeformParser（自由文本消息解析器）；
    4. 创建通信规划器（SampleCommunication）。
  注意：所有场上感知都来自本地 wm，不使用任何“全知”全局单例。
 */
SamplePlayer::SamplePlayer()
    : PlayerAgent(),
      M_communication(),
      M_field_evaluator( createFieldEvaluator() ),
      M_action_generator( createActionGenerator() )
{
    // Create audio memory (AudioMemory) to cache and parse teammates say messages
    // 中文：创建听觉记忆（AudioMemory），用于缓存并解析队友发来的 say 语音消息
    boost::shared_ptr< AudioMemory > audio_memory( new AudioMemory );

    M_worldmodel.setAudioMemory( audio_memory );
    // Attach to local WorldModel
    // 中文：挂到本地 WorldModel

    //
    // Register communication message parser (parse heard say into structured info in local wm)
    // 中文：注册通信消息解析器（将听到的 say 语音解析为本地 wm 中的结构化信息）
    //
    addSayMessageParser( SayMessageParser::Ptr( new BallMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new PassMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new InterceptMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new GoalieMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new GoalieAndPlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new OffsideLineMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new DefenseLineMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new WaitRequestMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new PassRequestMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new DribbleMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new BallGoalieMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new OnePlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new TwoPlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new ThreePlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new SelfMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new TeammateMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new OpponentMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new BallPlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new StaminaMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new RecoveryMessageParser( audio_memory ) ) );

    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 9 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 8 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 7 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 6 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 5 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 4 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 3 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 2 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 1 >( audio_memory ) ) );

    //
    // Set freeform message parser
    // 中文：设置自由文本（freeform）消息解析器
    //
    setFreeformParser( FreeformParser::Ptr( new FreeformParser( M_worldmodel ) ) );

    //
    // Set action generator (not added here by default; see createActionGenerator())
    // 中文：设置动作生成器（默认不在此处添加，详见 createActionGenerator()）
    //
    // M_action_generators.push_back( ActionGenerator::Ptr( new PassGenerator() ) );

    //
    // Create and set the communication planner (default SampleCommunication)
    // 中文：创建并设置通信规划器（默认使用 SampleCommunication）
    //
    M_communication = Communication::Ptr( new SampleCommunication() );
}

/*-------------------------------------------------------------------*/
/*!
  SamplePlayer 析构函数（本队无需额外资源释放，保留为空实现）。
 */
SamplePlayer::~SamplePlayer()
{

}

/*-------------------------------------------------------------------*/
/*!
  初始化实现（重写自基类）。
  步骤：
    1. 调用 PlayerAgent::initImpl() 完成基类客户端 / WorldModel 初始化；
    2. 初始化并读取阵型配置（Strategy，允许使用的全局只读单例）；
    3. 读取踢球表（KickTable）。
  返回 true 表示初始化成功。
 */
bool
SamplePlayer::initImpl( CmdLineParser & cmd_parser )
{
    bool result = PlayerAgent::initImpl( cmd_parser );

    // Read team's extra command-line options
    // 中文：读取本队额外的命令行选项
    result &= Strategy::instance().init( cmd_parser );

    rcsc::ParamMap my_params( "Additional options" );
#if 0
    std::string param_file_path = "params";
    param_map.add()
        ( "param-file", "", &param_file_path, "specified parameter file" );
#endif

    cmd_parser.parse( my_params );

    if ( cmd_parser.count( "help" ) > 0 )
    {
        my_params.printHelp( std::cout );
        return false;
    }

    if ( cmd_parser.failed() )
    {
        std::cerr << "player: ***WARNING*** detected unsuppprted options: ";
        cmd_parser.print( std::cerr );
        std::cerr << std::endl;
    }

    if ( ! result )
    {
        return false;
    }

    if ( ! Strategy::instance().read( config().configDir() ) )
    {
        std::cerr << "***ERROR*** Failed to read team strategy." << std::endl;
        return false;
    }

    if ( KickTable::instance().read( config().configDir() + "/kick-table" ) )
    {
        std::cerr << "Loaded the kick table: ["
                  << config().configDir() << "/kick-table]"
                  << std::endl;
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  主决策函数（每周期被调用，是球员智能的总入口）。
  流程：
    1. 更新阵型（Strategy）与场上分析（FieldAnalyzer）信息；
    2. 重建态势评估器与动作生成器，并交给 ActionChainHolder；
    3. doPreprocess() 处理冻结 / 归位 / 定位误差 / 找球等特例；
    4. 根据“是否控球”有选择地更新动作链（ActionChain）；
    5. 由 Strategy 创建本号位战术角色并执行；其余按比赛模式
       （PlayOn / 点球 / 其他定位球）分派到对应行为。
  注意：所有感知均来自本地 world()，不使用“全知”全局单例。
 */
void
SamplePlayer::actionImpl()
{
    try
    {
    //
    // Update formation (Strategy) and field analyzer (FieldAnalyzer)
    // 中文：更新阵型（Strategy）与场上分析器（FieldAnalyzer）
    //
    Strategy::instance().update( world() );
    FieldAnalyzer::instance().update( world() );

    // ---- WrightEagle fusion Phase 4.1/4.2 modules (EXPERIMENTAL, default OFF) ----
    // 中文：---- WrightEagle 融合 Phase 4.1/4.2 模块（实验态，默认关闭）----
    // OpponentModel：对手行为画像（逼抢频率/防线深度/进攻倾向），内部每 100 周期更新一次。
    // ParamEngine：基于对手画像的动态参数调节（侵略性/防线锚点/逼抢距离/射门距离），内部每 50 周期更新一次。
    // Audit 2026-08-05: outputs currently have NO consumers (fake activation),
    // 中文：审计发现当前计算产物无消费端（"假生效"），故默认关闭以免空耗算力；
    // so they are compiled-out unless FM_ENABLE_OPPONENT_ADAPTATION is defined.
    // 中文：仅当定义 FM_ENABLE_OPPONENT_ADAPTATION 时才编译进来（观察模式）。
    // Audit fix 2026-08-05 (later same day): internal pipeline is now complete —
    // 中文：同日审计修复：模块内部管线已闭环——
    // playerProfile() is consumed by ParamEngine's press-distance refinement,
    // 中文：playerProfile() 已被 ParamEngine 的逼抢距离细化消费，
    // and both reset()s are wired to BeforeKickOff below.
    // 中文：两个 reset() 已接入下方 BeforeKickOff 分支。
    // ParamEngine::current() still has no downstream consumer, so keep default OFF.
    // 中文：但 ParamEngine::current() 仍无下游消费端，故保持默认关闭。
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
    // Reset both models at kick-off (2026-08-05 audit fix: wire the previously
    // zero-caller reset() of both singletons) so stale profiles never carry over
    // across halves / restarts; update normally otherwise.
    // 中文：开球前重置两个模型（2026-08-05 审计修复：接入此前零调用的
    // 两个 reset()），避免陈旧画像跨半场/重开残留；其余周期正常更新。
    if ( world().gameMode().type() == GameMode::BeforeKickOff )
    {
        OpponentModel::instance().reset();
        ParamEngine::instance().reset();
    }
    else
    {
        OpponentModel::instance().update( world() );
        ParamEngine::instance().update( world() );
    }
#endif

    // ---- formation integrity monitor (P2-local) ----
    // 中文：---- 阵型完整度监控（P2-本地）----
    // 提炼自 formation_coordinator 的 formationIntegrity()，纯本地计算。
    // 中文：提炼自 formation_coordinator 的 formationIntegrity()，纯本地计算。
    // 每 300 周期由 1 号门将输出一次到日志，作为阵型崩坏的自适应信号（debug 用途）。
    // 中文：每 300 周期由 1 号门将输出一次到日志，作为阵型崩坏的自适应信号（debug 用途）。
    {
        static int s_last_report_cycle = -300;
        const int now = world().time().cycle();
        if ( world().self().unum() == 1
             && now - s_last_report_cycle >= 300 )
        {
            s_last_report_cycle = now;
            const double integrity = tactical::getFormationIntegrity( world() );
            dlog.addText( Logger::TEAM,
                          __FILE__": [FormationIntegrity] cycle=%d integrity=%.3f",
                          now, integrity );
            std::cerr << config().teamName() << ":"
                      << " [FormationIntegrity] cycle=" << now
                      << " integrity=" << integrity << std::endl;
        }
    }

    //
    // Prepare action chain (rebuild evaluator/generator and hand to ActionChainHolder)
    // 中文：准备动作链（重建评估器 / 生成器并交给 ActionChainHolder）
    //
    M_field_evaluator = createFieldEvaluator();
    M_action_generator = createActionGenerator();

    ActionChainHolder::instance().setFieldEvaluator( M_field_evaluator );
    ActionChainHolder::instance().setActionGenerator( M_action_generator );

    //
    // Special case handling (tackle-freeze, object localization accuracy, queue intent, etc.)
    // 中文：特殊情况处理（被铲冻结、物体定位精度、队列意图等）
    //
    if ( doPreprocess() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": preprocess done" );
        return;
    }

    //
    // Update action chain (ActionChain)
    // 中文：更新动作链（ActionChain）
    //
    // Optimization: only when our team can kick (self or teammate) and opponent cannot,
    // 中文：优化点：仅当本队确实能踢球（自己或队友可踢）且对手不可踢时，
    // Update action chain only then; previously recomputed unconditionally each cycle, wasteful even when opp has possession
    // 中文：才更新动作链。此前每个周期都无条件重算，即使对手控球也浪费
    // 8~12ms Best-First Search computation. Action chain only matters for the ball-possessing side.
    // 中文：8~12ms 的 Best-First Search 计算。动作链只对有球一方的决策有意义。
    //
    if ( ! world().existKickableOpponent()
         && ( world().self().isKickable()
              || world().existKickableTeammate() ) )
    {
        ActionChainHolder::instance().update( world() );
    }


    //
    // Create the tactical role (SoccerRole) for the current unum
    // 中文：创建当前号位对应的战术角色（SoccerRole）
    //
    SoccerRole::Ptr role_ptr;
    {
        role_ptr = Strategy::i().createRole( world().self().unum(), world() );

        if ( ! role_ptr )
        {
            // Defensive fix: on role creation failure, skip cycle instead of disconnecting.
            // 中文：防御性修复：角色创建失败时不断开连接，只跳过该周期
            // Original code called M_client->setServerAlive(false), causing the player to drop out permanently
            // 中文：原代码会调用 M_client->setServerAlive(false) 导致球员永久掉线
            // Now changed to log error and keep connection, player stays still this cycle
            // 中文：现改为记录错误并保持连接，球员该周期保持静止
            std::cerr << config().teamName() << ": "
                      << world().self().unum()
                      << " Warning: Role creation failed at cycle "
                      << world().time().cycle()
                      << ", skipping action (player stays connected)"
                      << std::endl;
            dlog.addText( Logger::TEAM,
                          __FILE__": Role creation failed for unum=%d cycle=%d, skipping",
                          world().self().unum(), world().time().cycle() );
            return;
        }
    }


    //
    // if role accepts execution (acceptExecution), hand directly to that role
    // 中文：若角色自身接受执行（acceptExecution），则直接交给该角色处理
    //
    if ( role_ptr->acceptExecution( world() ) )
    {
        role_ptr->execute( this );
        return;
    }


    //
    // Normal play (PlayOn) mode: directly execute role behavior
    // 中文：正常比赛（PlayOn）模式：直接执行角色行为
    //
    if ( world().gameMode().type() == GameMode::PlayOn )
    {
        // =========================================================
        // 批68: 接应激活——长传来球「人到」干预（预注册=球队知识库40号档§21）
        // 诊断链(十场GT复算): 69% 控球段死于长传被截, 62% 有接应者但 98% 全程静止,
        // 竞速模拟 68% 可赢——接应者被既有拦截闸门(self_min<=3~4)卡在站位分支。
        // 供给型干预(铁律19): 让「去接传球」这个好选择更容易出现。
        // 触发: PlayOn && 我不可踢 && 球速>1.0 && 无kickable对手/队友 &&
        //       停球点距我<15m && 我是距停球点最近的我方球员(排除GK, 严格小于防双追)
        // 动作: Body_Intercept + Neck_OffensiveInterceptNeck (与role拦截分支同款)
        // =========================================================
        if ( ! world().self().isKickable()
             && ! world().self().goalie()
             && world().ball().vel().r() > 1.0
             && ! world().existKickableOpponent()
             && ! world().existKickableTeammate() )
        {
            // 阻尼外推停球点(40拍, ballDecay≈0.94)
            Vector2D stop_point = world().ball().pos();
            Vector2D v = world().ball().vel();
            for ( int i = 0; i < 40; ++i )
            {
                stop_point += v;
                v *= ServerParam::i().ballDecay();
            }

            const double my_d = stop_point.dist( world().self().pos() );
            if ( my_d < 15.0 )
            {
                // 我是距停球点最近的我方球员? (可见队友口径, 排除GK)
                double mate_d = 100.0;
                const PlayerPtrCont & mates = world().teammatesFromBall();
                for ( PlayerPtrCont::const_iterator it = mates.begin(),
                          end = mates.end();
                      it != end;
                      ++it )
                {
                    if ( (*it)->goalie() ) continue;
                    const double d = (*it)->pos().dist( stop_point );
                    if ( d < mate_d ) mate_d = d;
                }

                if ( my_d < mate_d )
                {
                    dlog.addText( Logger::TEAM,
                                  "b68: passChase stop=(%.1f %.1f) my_d=%.1f mate_d=%.1f",
                                  stop_point.x, stop_point.y, my_d, mate_d );
                    this->debugClient().addMessage( "b68PassChase" );
                    Body_Intercept().execute( this );
                    this->setNeckAction( new Neck_OffensiveInterceptNeck() );
                    return;
                }
            }
        }

        role_ptr->execute( this );
        return;
    }


    //
    // Penalty kick mode
    // 中文：点球（PenaltyKick）模式
    //
    if ( world().gameMode().isPenaltyKickMode() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": penalty kick" );
        Bhv_PenaltyKick().execute( this );
        return;
    }

    //
    // Other set play (SetPlay) modes
    // 中文：其他定位球（SetPlay）模式
    //
    Bhv_SetPlay().execute( this );

    }
    // end try
    // 中文：结束 try 块
    catch ( const std::exception & e )
    {
        // Defensive fix: catch all C++ exceptions to avoid crash/disconnect.
        // 中文：防御性修复：捕获所有 C++ 异常，防止球员因未捕获异常崩溃掉线
        std::cerr << config().teamName() << ": "
                  << world().self().unum()
                  << " [EXCEPTION] at cycle " << world().time().cycle()
                  << ": " << e.what()
                  << " — skipping action, player stays connected"
                  << std::endl;
        dlog.addText( Logger::TEAM,
                      __FILE__": EXCEPTION at cycle=%d: %s",
                      world().time().cycle(), e.what() );
    }
    catch ( ... )
    {
        // Catch unknown exceptions
        // 中文：捕获未知异常
        std::cerr << config().teamName() << ": "
                  << world().self().unum()
                  << " [UNKNOWN EXCEPTION] at cycle " << world().time().cycle()
                  << " — skipping action, player stays connected"
                  << std::endl;
    }
}

/*-------------------------------------------------------------------*/
/*!
  动作开始回调（每周期动作执行前由基类调用）。
  本队暂未在此做特殊处理（保留为空）。
 */
void
SamplePlayer::handleActionStart()
{

}

/*-------------------------------------------------------------------*/
/*!
  动作结束回调（每周期动作执行后由基类调用）。
  在此把本地的球 / 自身定位与速度信息写入调试日志（dlog），
  并在调试客户端上绘制防守线、越位线等参考线（仅在自身定位有效时）。
 */
void
SamplePlayer::handleActionEnd()
{
    if ( world().self().posValid() )
    // draw debug info only when self localization valid
    // 中文：自身定位有效时才绘制调试信息
    {
#if 0
        const ServerParam & SP = ServerParam::i();
        //
        // inside of pitch
        // 中文：球场内
        //

        // top,lower
        // 中文：顶部下区
        debugClient().addLine( Vector2D( world().ourOffenseLineX(),
                                         -SP.pitchHalfWidth() ),
                               Vector2D( world().ourOffenseLineX(),
                                         -SP.pitchHalfWidth() + 3.0 ) );
        // top,lower
        // 中文：顶部下区
        debugClient().addLine( Vector2D( world().ourDefenseLineX(),
                                         -SP.pitchHalfWidth() ),
                               Vector2D( world().ourDefenseLineX(),
                                         -SP.pitchHalfWidth() + 3.0 ) );

        // bottom,upper
        debugClient().addLine( Vector2D( world().theirOffenseLineX(),
                                         +SP.pitchHalfWidth() - 3.0 ),
                               Vector2D( world().theirOffenseLineX(),
                                         +SP.pitchHalfWidth() ) );
        //
        debugClient().addLine( Vector2D( world().offsideLineX(),
                                         world().self().pos().y - 15.0 ),
                               Vector2D( world().offsideLineX(),
                                         world().self().pos().y + 15.0 ) );

        // outside of pitch
        // 中文：球场外

        // top,upper
        // 中文：顶部上区
        debugClient().addLine( Vector2D( world().ourOffensePlayerLineX(),
                                         -SP.pitchHalfWidth() - 3.0 ),
                               Vector2D( world().ourOffensePlayerLineX(),
                                         -SP.pitchHalfWidth() ) );
        // top,upper
        // 中文：顶部上区
        debugClient().addLine( Vector2D( world().ourDefensePlayerLineX(),
                                         -SP.pitchHalfWidth() - 3.0 ),
                               Vector2D( world().ourDefensePlayerLineX(),
                                         -SP.pitchHalfWidth() ) );
        // bottom,lower
        debugClient().addLine( Vector2D( world().theirOffensePlayerLineX(),
                                         +SP.pitchHalfWidth() ),
                               Vector2D( world().theirOffensePlayerLineX(),
                                         +SP.pitchHalfWidth() + 3.0 ) );
        // bottom,lower
        debugClient().addLine( Vector2D( world().theirDefensePlayerLineX(),
                                         +SP.pitchHalfWidth() ),
                               Vector2D( world().theirDefensePlayerLineX(),
                                         +SP.pitchHalfWidth() + 3.0 ) );
#else
        // Defense line (short segments at top/bottom ends).
        // 中文：防守线（上 / 下两端各画一小段）
        debugClient().addLine( Vector2D( world().ourDefenseLineX(),
                                         world().self().pos().y - 2.0 ),
                               Vector2D( world().ourDefenseLineX(),
                                         world().self().pos().y + 2.0 ) );

        // Offside line (drawn above/below own y as segments)
        // 中文：越位线（以自身 y 为中心上下各画一段）
        debugClient().addLine( Vector2D( world().offsideLineX(),
                                         world().self().pos().y - 15.0 ),
                               Vector2D( world().offsideLineX(),
                                         world().self().pos().y + 15.0 ) );
#endif
    }

    //
    // Log ball position and velocity to debug log
    // 中文：记录球的位置与速度信息到调试日志
    //
    dlog.addText( Logger::WORLD,
                  "WM: BALL pos=(%lf, %lf), vel=(%lf, %lf, r=%lf, ang=%lf)",
                  world().ball().pos().x,
                  world().ball().pos().y,
                  world().ball().vel().x,
                  world().ball().vel().y,
                  world().ball().vel().r(),
                  world().ball().vel().th().degree() );


    dlog.addText( Logger::WORLD,
                  "WM: SELF move=(%lf, %lf, r=%lf, th=%lf)",
                  world().self().lastMove().x,
                  world().self().lastMove().y,
                  world().self().lastMove().r(),
                  world().self().lastMove().th().degree() );

    Vector2D diff = world().ball().rpos() - world().ball().rposPrev();
    dlog.addText( Logger::WORLD,
                  "WM: BALL rpos=(%lf %lf) prev_rpos=(%lf %lf) diff=(%lf %lf)",
                  world().ball().rpos().x,
                  world().ball().rpos().y,
                  world().ball().rposPrev().x,
                  world().ball().rposPrev().y,
                  diff.x,
                  diff.y );

    Vector2D ball_move = diff + world().self().lastMove();
    Vector2D diff_vel = ball_move * ServerParam::i().ballDecay();
    dlog.addText( Logger::WORLD,
                  "---> ball_move=(%lf %lf) vel=(%lf, %lf, r=%lf, th=%lf)",
                  ball_move.x,
                  ball_move.y,
                  diff_vel.x,
                  diff_vel.y,
                  diff_vel.r(),
                  diff_vel.th().degree() );
}

/*-------------------------------------------------------------------*/
/*!
  服务器参数到达回调（收到 (server_param) 时由基类调用）。
  在此创建踢球表（KickTable）；若服务器处于 Keepaway 模式，
  则把通信规划器切换为 KeepawayCommunication。
 */
void
SamplePlayer::handleServerParam()
{
    if ( KickTable::instance().createTables() )
    {
        std::cerr << world().teamName() << ' '
                  << world().self().unum() << ": "
                  << " KickTable created."
                  << std::endl;
    }
    else
    {
        std::cerr << world().teamName() << ' '
                  << world().self().unum() << ": "
                  << " KickTable failed..."
                  << std::endl;
        M_client->setServerAlive( false );
    }


    if ( ServerParam::i().keepawayMode() )
    {
        std::cerr << "set Keepaway mode communication." << std::endl;
        M_communication = Communication::Ptr( new KeepawayCommunication() );
    }
}

/*-------------------------------------------------------------------*/
/*!
  球员参数到达回调（收到 (player_param) 时由基类调用）。
  本队暂未做特殊处理（保留为空）。
 */
void
SamplePlayer::handlePlayerParam()
{

}

/*-------------------------------------------------------------------*/
/*!
  球员类型到达回调（收到 (player_type) 时由基类调用）。
  本队暂未做特殊处理（保留为空）。
 */
void
SamplePlayer::handlePlayerType()
{

}

/*-------------------------------------------------------------------*/
/*!
  通信决策函数（每周期被调用，决定本球员要发送的 say 语音消息）。
  若有通信规划器，则调用其 execute() 生成并发送消息。
 */
void
SamplePlayer::communicationImpl()
{
    if ( M_communication )
    {
        M_communication->execute( this );
    }
}

/*-------------------------------------------------------------------*/
/*!
  主决策前的预处理（返回 true 表示已处理并直接结束本周期）。
  依次检查：被铲球冻结、开球前 / 进球后归位、自身定位误差、
  找球、默认视角、射门机会、接传球消息、队列意图、同时踢球。
  任何一项命中即 return true，不再进入常规角色决策。
 */
bool
SamplePlayer::doPreprocess()
{
    // Check in order: tackle freeze cleared / self localization / find ball / queue intent / simultaneous kick
    // 中文：依次检查：铲球冻结是否解除 / 自身定位精度 / 找球 / 队列意图 / 同时踢球

    const WorldModel & wm = this->world();
    // Local WorldModel, the team's sole info source
    // 中文：本地 WorldModel，本队唯一信息来源

    dlog.addText( Logger::TEAM,
                  __FILE__": (doPreProcess)" );

    //
    // frozen by tackle effect (tackle expires not reached), wait in place & face ball
    // 中文：被铲球效果冻结（tackle expires 未到），原地等待并面向球
    //
    if ( wm.self().isFrozen() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": tackle wait. expires= %d",
                      wm.self().tackleExpires() );
        // turn neck toward ball to observe it
        // 中文：脖子转向球，以便观察球
        this->setViewAction( new View_Tactical() );
        this->setNeckAction( new Neck_TurnToBallOrScan() );
        return true;
    }

    //
    // Before kick-off (BeforeKickOff) or after goal (AfterGoal): return to initial positioning
    // 中文：开球前（BeforeKickOff）或进球后（AfterGoal）：回到初始站位
    //
    if ( wm.gameMode().type() == GameMode::BeforeKickOff
         || wm.gameMode().type() == GameMode::AfterGoal_ )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": before_kick_off" );
        Vector2D move_point =  Strategy::i().getPosition( wm.self().unum() );
        Bhv_CustomBeforeKickOff( move_point ).execute( this );
        this->setViewAction( new View_Tactical() );
        return true;
    }

    //
    // self localization error too large: emergency handling (incl. view switch)
    // 中文：自身定位误差过大：执行紧急处理（含切换视角）
    //
    if ( ! wm.self().posValid() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": invalid my pos" );
        Bhv_Emergency().execute( this );
        // includes change view
        // 中文：包含切换视角
        return true;
    }

    //
    // Ball localization error too large: switch to tactical view and turn head / body to find ball
    // 中文：球定位误差过大：切换战术视角并转头 / 转身找球
    //
    const int count_thr = 2;
    if ( wm.ball().posCount() > count_thr
         || ( wm.gameMode().type() != GameMode::PlayOn
              && wm.ball().seenPosCount() > count_thr + 10 ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": search ball" );
        this->setViewAction( new View_Tactical() );
        Bhv_NeckBodyToBall().execute( this );
        return true;
    }

    //
    // Set default tactical view (View_Tactical)
    // 中文：设置默认战术视角（View_Tactical）
    //

    this->setViewAction( new View_Tactical() );

    //
    // Check shooting opportunity
    // 中文：检查射门机会
    //
    if ( doShoot() )
    {
        return true;
    }

    //
    // Check heard pass messages (must be before doIntention to avoid missing passes)
    // 中文：检查听到的传球消息（必须在 doIntention 之前，以免漏接传球）
    //
    if ( doHeardPassReceive() )
    {
        return true;
    }

    //
    // Check queued intention to execute
    // 中文：检查队列中待执行的意图（intention）
    //
    if ( this->doIntention() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": do queued intention" );
        return true;
    }

    //
    // Check "simultaneous kick" case (kickable at same time as opponent)
    // 中文：检查“同时踢球”情形（与对手同时可踢球）
    //
    if ( doForceKick() )
    {
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  射门处理：若当前处于可踢球状态、非间接任意球、且比赛未停表，
  则经严格检查（Bhv_StrictCheckShoot）后执行射门；成功后清空意图并返回 true。
 */
bool
SamplePlayer::doShoot()
{
    const WorldModel & wm = this->world();

    if ( wm.gameMode().type() != GameMode::IndFreeKick_
         && wm.time().stopped() == 0
         && wm.self().isKickable()
         && Bhv_StrictCheckShoot().execute( this ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": shooted" );

        // Clear previously set intention after successful shoot
        // 中文：射门成功后清空之前设定的意图
        this->setIntention( static_cast< SoccerIntention * >( 0 ) );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  同时踢球处理：在 PlayOn 模式下，若自己（非门将）可踢球且场上存在可踢球的对手
  （即发生“同时争球”），则强制把球一脚踢向对方球门方向，避免被断。
  若位置偏边路则踢向中路偏上的“传中”点。
 */
bool
SamplePlayer::doForceKick()
{
    const WorldModel & wm = this->world();

    if ( wm.gameMode().type() == GameMode::PlayOn
         && ! wm.self().goalie()
         && wm.self().isKickable()
         && wm.existKickableOpponent() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": simultaneous kick" );
        this->debugClient().addMessage( "SimultaneousKick" );
        Vector2D goal_pos( ServerParam::i().pitchHalfLength(), 0.0 );

        // 中文：合规化——"拉边传中"判定用场半宽比例替代裸数字 10.0（pitchHalfWidth()*0.29≈9.86，语义等价）
        if ( wm.self().pos().x > 36.0
             && wm.self().pos().absY() > ServerParam::i().pitchHalfWidth() * 0.29 )
        {
            goal_pos.x = 45.0;
            // Wing case: target becomes central-upper crossing point
            // 中文：边路情形：目标改为中路偏上的传中点
            dlog.addText( Logger::TEAM,
                          __FILE__": simultaneous kick cross type" );
        }
        Body_KickOneStep( goal_pos,
                          ServerParam::i().ballSpeedMax()
                          ).execute( this );
        this->setNeckAction( new Neck_ScanField() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  听到队友传球消息后的接球处理。
  步骤：
    1. 校验传球消息（2 周期内、接收者为本球员、且未重复处理）；
    2. 比较自己与对手的截球周期，能先于对手截到则直接截球；
    3. 否则按“卡位 / 智能移动”策略跑向接球点，并设置增强版接球意图
       （IntentionReceive）以在后续周期持续接球。
  所有感知来自本地 wm / audioMemory（听觉记忆）。
 */
bool
SamplePlayer::doHeardPassReceive()
{
    const WorldModel & wm = this->world();

    // Accept pass messages within 2 cycles (not only exactly current cycle)
    // 中文：接受 2 个周期内的传球消息（不局限于恰好当前周期）
    if ( wm.audioMemory().passTime().cycle() < wm.time().cycle() - 1
         || wm.audioMemory().pass().empty()
         || wm.audioMemory().pass().front().receiver_ != wm.self().unum() )
    {
        return false;
    }

    // Prevent duplicate handling of same pass message (dedup).
    // 中文：防止重复处理同一条传球消息（去重保护）
    static int s_last_processed_pass_cycle = -1;
    if ( wm.audioMemory().passTime().cycle() == s_last_processed_pass_cycle )
    {
        return false;
    }
    s_last_processed_pass_cycle = wm.audioMemory().passTime().cycle();

    int self_min = wm.interceptTable()->selfReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();
    Vector2D heard_pos = wm.audioMemory().pass().front().receive_pos_;

    // --- Extract ball velocity info (PassMessage sets both ball and pass info) ---
    // 中文：─── 提取球速信息（PassMessage 同时设置了 ball 和 pass 信息）───
    Vector2D heard_ball_vel( 0.0, 0.0 );
    if ( wm.audioMemory().ballTime() == wm.time()
         && ! wm.audioMemory().ball().empty() )
    {
        heard_ball_vel = wm.audioMemory().ball().front().vel_;
    }
    // If ball speed is 0, estimate from current ball position and target point
    // 中文：如果球速为0,基于球当前位置和目标点估算
    if ( heard_ball_vel.r() < 0.01 )
    {
        Vector2D ball_to_target = heard_pos - wm.ball().pos();
        double dist = ball_to_target.r();
        if ( dist > 1.0 )
        {
            heard_ball_vel = ball_to_target.setLengthVector( 2.5 );
            // Typical pass speed
            // 中文：典型传球速度
        }
    }

    double dist_to_target = wm.self().pos().dist( heard_pos );

    dlog.addText( Logger::TEAM,
                  __FILE__":  (doHeardPassReceive) heard_pos(%.2f %.2f)"
                  " ball_vel(%.2f %.2f) dist=%.2f self_min=%d opp_min=%d",
                  heard_pos.x, heard_pos.y,
                  heard_ball_vel.x, heard_ball_vel.y,
                  dist_to_target,
                  self_min, opp_min );

    bool can_intercept = ( ! wm.existKickableTeammate()
                           && wm.ball().posCount() <= 1
                           && wm.ball().velCount() <= 1
                           && self_min < 20 );

    if ( can_intercept && self_min < 6 )
    {
        // Ball very close, intercept directly
        // 中文：球非常近,直接截球
        dlog.addText( Logger::TEAM,
                      __FILE__": (doHeardPassReceive) intercept cycle=%d. direct intercept",
                      self_min );
        this->debugClient().addMessage( "Comm:Recv:Intercept" );
        Body_Intercept().execute( this );
        this->setNeckAction( new Neck_TurnToBall() );
    }
    else if ( can_intercept && self_min < opp_min )
    {
        // We can intercept the ball before the opponent
        // 中文：我们能在对手之前截球
        dlog.addText( Logger::TEAM,
                      __FILE__": (doHeardPassReceive) can intercept before opp."
                      " self=%d opp=%d", self_min, opp_min );
        this->debugClient().addMessage( "Comm:Recv:InterceptEarly" );
        Body_Intercept().execute( this );
        this->setNeckAction( new Neck_TurnToBall() );
    }
    else
    {
        // --- Smart movement: use positioning strategy ---
        // 中文：─── 智能移动:使用卡位策略 ───
        // Check for nearby opponents; if any, move toward receiving point but biased to blocking
        // 中文：检查附近是否有对手,如果有则向接球点方向移动但偏向卡位
        const PlayerPtrCont & opps = wm.opponentsFromSelf();
        Vector2D move_target = heard_pos;

        // If an opponent is nearby (< 5m), block early
        // 中文：如果附近有对手(< 5m),提前卡位
        if ( ! opps.empty() && opps.front()->distFromSelf() < 5.0 )
        {
            Vector2D nearest_opp_pos = opps.front()->pos() + opps.front()->vel();
            Vector2D opp_to_target = heard_pos - nearest_opp_pos;
            double opp_to_target_dist = opp_to_target.r();

            if ( opp_to_target_dist > 0.5 )
            {
                // Blocking: stand between opponent and receiving point
                // 中文：卡位: 站在对手和接球点之间
                double shield_dist = std::min( 1.5, opp_to_target_dist * 0.4 );
                move_target = heard_pos - opp_to_target.setLengthVector( shield_dist );

                dlog.addText( Logger::TEAM,
                              __FILE__": (doHeardPassReceive) shield move."
                              " opp_dist=%.2f target(%.1f,%.1f)",
                              opps.front()->distFromSelf(),
                              move_target.x, move_target.y );
                this->debugClient().addMessage( "Comm:Recv:Shield" );
            }
        }

        this->debugClient().setTarget( move_target );
        this->debugClient().addMessage( "Comm:Recv:SmartGo" );

        // Use distance-aware dash power
        // 中文：使用距离感知的冲刺力度
        double smart_dash = ServerParam::i().maxDashPower();
        if ( dist_to_target < 3.0 )
        {
            smart_dash *= 0.4;
            // Very close, no need for full power
            // 中文：很近,不用全力
        }
        else if ( dist_to_target < 8.0 )
        {
            smart_dash *= 0.7;
            // Medium distance
            // 中文：中等距离
            // Medium distance: keep at least 60% power to ensure receiving response
            // 中文：中距离：至少保留 60% 力度，保证接球响应速度
            smart_dash = std::max( smart_dash, ServerParam::i().maxDashPower() * 0.6 );
        }
        else if ( dist_to_target > 20.0 )
        {
            smart_dash = std::min( smart_dash, 80.0 );
            // Too far to catch up
            // 中文：太远可能追不上
            smart_dash = std::max( smart_dash, ServerParam::i().maxDashPower() * 0.6 );
        }
        else
        {
            // Farther but not extreme: still ensure enough response speed
            // 中文：较远但非极远：同样保证足够的响应速度
            smart_dash = std::max( smart_dash, ServerParam::i().maxDashPower() * 0.6 );
        }

        Body_GoToPoint( move_target,
                        0.5,
                        smart_dash,
                        100,
                        // Max running cycles
                        // 中文：最大奔跑周期数
                        false,
                        // Backward dash not allowed
                        // 中文：不允许向后冲刺
                        true
                        // Keep stamina recovery
                        // 中文：保留体力恢复（recovery）
                        ).execute( this );
        this->setNeckAction( new Neck_TurnToBall() );
    }

    // --- Set enhanced IntentionReceive ---
    // 中文：─── 设置增强版 IntentionReceive ───
    this->setIntention( new IntentionReceive( heard_pos,
                                              heard_ball_vel,
                                              ServerParam::i().maxDashPower(),
                                              0.9,
                                              15,
                                              // Changed to 15 steps, giving long passes enough time
                                              // 中文：改为 15 步,给远距离传球足够时间
                                              wm.time() ) );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  返回当前使用的态势评估器（FieldEvaluator）指针。
 */
FieldEvaluator::ConstPtr
SamplePlayer::getFieldEvaluator() const
{
    return M_field_evaluator;
}

/*-------------------------------------------------------------------*/
/*!
  创建并返回本队使用的态势评估器（SampleFieldEvaluator）。
  被构造函数与 actionImpl() 调用，用于评估场上态势分值。
 */
FieldEvaluator::ConstPtr
SamplePlayer::createFieldEvaluator() const
{
    return FieldEvaluator::ConstPtr( new SampleFieldEvaluator );
}


/*-------------------------------------------------------------------*/
/*!
  创建并返回本队使用的动作生成器（CompositeActionGenerator）。
  各子生成器（射门 / 严格传球 / 传中 / 直接传球 / 短盘带 / 自身传球 / 简单盘带）
  通过“动作链长度过滤器”限定其生效的链步骤（step 0 或 step 1+），
  从而支持多步组合（如 传球→传球→射门、传球→盘带→射门）。
  注意：实际头文件包含放在函数定义之前（见下方 #include）。
*/
#include "actgen_cross.h"
#include "actgen_direct_pass.h"
#include "actgen_self_pass.h"
#include "actgen_strict_check_pass.h"
#include "actgen_short_dribble.h"
#include "actgen_hold.h"
#include "actgen_through_pass.h"
#include "actgen_simple_dribble.h"
#include "actgen_shoot.h"
#include "actgen_action_chain_length_filter.h"

ActionGenerator::ConstPtr
SamplePlayer::createActionGenerator() const
{
    CompositeActionGenerator * g = new CompositeActionGenerator();

    //
    // Shoot
    // 中文：射门
    //
    // Change: min chain length 2 -> 1, allow direct shot at step 0
    // 中文：改动：最小链长由 2 改为 1，允许在 step 0 直接射门。
    // Original min=2 meant the holder could only use shoot as the 2nd or later step in the chain
    // 中文：原先 min=2 意味着持球者只能把射门作为链中第 2 步及以后的动作
    // (must follow pass / dribble), forcing each role to hardcode shoot logic;
    // 中文：（需在传球 / 盘带之后），迫使各角色硬编码射门逻辑；
    // After min=1, action chain can evaluate 'direct shot'
    // 中文：改为 min=1 后，动作链即可评估“直接射门”。
    //
    g->addGenerator( new ActGen_RangeActionChainLengthFilter
                     ( new ActGen_Shoot(),
                       1, ActGen_RangeActionChainLengthFilter::MAX ) );

    //
    // Strict pass check (StrictCheckPass)
    // 中文：严格检查传球（StrictCheckPass）
    //
    g->addGenerator( new ActGen_MaxActionChainLengthFilter
                     ( new ActGen_StrictCheckPass(), 3 ) );
                     // v5.1: 2->3, allow pass→pass→shoot sequences
                     // 中文：v5.1: 2→3，允许 传球→传球→射门 序列

    //
    // Cross
    // 中文：传中（Cross）
    //
    g->addGenerator( new ActGen_MaxActionChainLengthFilter
                     ( new ActGen_Cross(), 2 ) );
                     // Original 1->2, allow up to 2 steps
                     // 中文：原1→2，允许最多2步

    //
    // Direct pass
    // 中文：直接传球（DirectPass）
    //
    // Enabled: allow pass generation at chain step 1+ (after a dribble or a pass),
    // 中文：启用：允许在链 step 1+（盘带或一次传球之后）生成传球，
    // Thus supporting multi-step combos like pass->pass->shoot.
    // 中文：从而支持“传球→传球→射门”等多步组合。
    // min=2 means this generator only activates when chain length >= 2,
    // 中文：min=2 表示该生成器仅在链长 >= 2 时激活，
    // Thus it won't compete with step 0's StrictCheckPass.
    // 中文：因此不会与 step 0 的 StrictCheckPass 相互竞争。
    //
    g->addGenerator( new ActGen_RangeActionChainLengthFilter
                     ( new ActGen_DirectPass(),
                       2, ActGen_RangeActionChainLengthFilter::MAX ) );

    //
    // Short dribble
    // 中文：短盘带（ShortDribble）
    //
    g->addGenerator( new ActGen_MaxActionChainLengthFilter
                     ( new ActGen_ShortDribble(), 2 ) );
                     // Original 1->2, allow up to 2 steps
                     // 中文：原1→2，允许最多2步

    //
    // Hold (v15 Phase 2.1)
    // 中文：保持球（Hold）——v15 Phase 2.1 新增
    //
    // Hold is a terminal action: it only makes sense as the first chain step
    // 中文：Hold 是终结性动作：只在链第一步（path 为空）生成，
    // (no follow-up after keeping the ball), so max chain length = 1.
    // 中文：（保持球之后无后续动作），故最大链长设为 1。
    // The generator itself also guards: PlayOn only, self must be holder.
    // 中文：生成器内部另有守卫：仅 PlayOn 模式（与执行侧 CancelChainHold 一致），且持球者必须是本球员。
    //
    g->addGenerator( new ActGen_MaxActionChainLengthFilter
                     ( new ActGen_Hold(), 1 ) );

    //
    // Through pass (WrightEagle fusion mainline Phase 3.2)
    // 中文：直塞传球（WrightEagle 融合主线 Phase 3.2）
    //
    // Through pass is a first-step penetrating action: only generated when
    // 中文：直塞是第一脚穿透性动作：仅在链第一步生成
    // path is empty (max chain length = 1). Internal guards: PlayOn only,
    // 中文：（path 为空，最大链长 = 1）。内部守卫：仅 PlayOn、
    // self must be holder, ball must be advanced past midfield.
    // 中文：本机持球、球须已推进过中场。
    //
    // Audit 2026-08-05 ⑥ coexistence verdict (与 StrictCheckPass 并存结论):
    // 中文：审计 2026-08-05 ⑥ 并存分工结论：
    //   StrictCheckPass::createThroughPass = receiver-driven through passes
    //   中文：StrictCheckPass::createThroughPass = 以接球者为中心的直塞，
    //   under the strict safety mechanism, usable at any chain step <= 3;
    //   中文：走严格安全校验，可用于链长 ≤3 的任意步（支持传→传→射组合）；
    //   ActGen_ThroughPass = space-driven penetration behind the defensive line
    //   中文：ActGen_ThroughPass = 以防线身后空间为中心的穿透直塞，
    //   (fixed receive lanes + temporal opponent-race filter), first step only.
    //   中文：（固定接球走廊 + 时序对手竞速过滤），仅链首一步。
    //   The evaluator scores each chain once by its final predicted state
    //   中文：评估器按链末预测状态对每条链只评分一次，
    //   (no generator-specific double counting) — the two are complementary.
    //   中文：不存在按生成器重复计分——两者互补、同池竞争，故同时保留。
    //
    g->addGenerator( new ActGen_MaxActionChainLengthFilter
                     ( new ActGen_ThroughPass(), 1 ) );

    //
    // self pass / long dribble (SelfPass)
    // 中文：自身传球 / 长距离盘带（SelfPass）
    //
    g->addGenerator( new ActGen_MaxActionChainLengthFilter
                     ( new ActGen_SelfPass(), 2 ) );
                     // Original 1->2, allow up to 2 steps
                     // 中文：原1→2，允许最多2步

    //
    // simple dribble (SimpleDribble)
    // 中文：简单盘带（SimpleDribble）
    //
    // Enabled: allow dribble generation at chain step 1+ (after a pass or dribble),
    // 中文：启用：允许在链 step 1+（一次传球或盘带之后）生成盘带，
    // Thus supporting combos like pass->dribble->shoot.
    // 中文：从而支持“传球→盘带→射门”等组合。
    // min=2 means this generator only activates when chain length >= 2,
    // 中文：min=2 表示该生成器仅在链长 >= 2 时激活，
    // Thus it won't compete with step 0's ShortDribble.
    // 中文：因此不会与 step 0 的 ShortDribble 相互竞争。
    //
    g->addGenerator( new ActGen_RangeActionChainLengthFilter
                     ( new ActGen_SimpleDribble(),
                       2, ActGen_RangeActionChainLengthFilter::MAX ) );

    return ActionGenerator::ConstPtr( g );
}
