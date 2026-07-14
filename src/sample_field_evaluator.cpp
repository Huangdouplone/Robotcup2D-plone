// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_field_evaluator.h"

#include "field_analyzer.h"
#include "simple_pass_checker.h"
#include "predict_state.h"
#include "action_chain_graph.h"

#include <rcsc/player/player_evaluator.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/math_util.h>

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cfloat>

// #define DEBUG_PRINT

using namespace rcsc;

static const int VALID_PLAYER_THRESHOLD = 8;

/*-------------------------------------------------------------------*/
/*!

 */
static double evaluate_state( const PredictState & state );


/*-------------------------------------------------------------------*/
/*!

 */
SampleFieldEvaluator::SampleFieldEvaluator()
{

}

/*-------------------------------------------------------------------*/
/*!

 */
SampleFieldEvaluator::~SampleFieldEvaluator()
{

}

/*-------------------------------------------------------------------*/
/*!

 */
double
SampleFieldEvaluator::operator()( const PredictState & state,
                                  const std::vector< ActionStatePair > & path ) const
{
    double final_state_evaluation = evaluate_state( state );
  
    
       return   final_state_evaluation;


}




/*-------------------------------------------------------------------*/
/*!

 */
static
double
evaluate_state( const PredictState & state )
{
    const ServerParam & SP = ServerParam::i();

    const AbstractPlayerObject * holder = state.ballHolder();

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "========= (evaluate_state) ==========" );
#endif

    //
    // if holder is invalid, return bad evaluation
    //
    if ( ! holder )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX null holder" );
#endif
        return - DBL_MAX / 2.0;
    }

    const int holder_unum = holder->unum();


    //
    // ball is in opponent goal
    //
    if ( state.ball().pos().x > + ( SP.pitchHalfLength() - 0.1 )
         && state.ball().pos().absY() < SP.goalHalfWidth() + 2.0 )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) *** in opponent goal" );
#endif
        return +1.0e+7;
    }

    //
    // ball is in our goal
    //
    if ( state.ball().pos().x < - ( SP.pitchHalfLength() - 0.1 )
         && state.ball().pos().absY() < SP.goalHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX in our goal" );
#endif

        return -1.0e+7;
    }


    //
    // out of pitch
    //
    if ( state.ball().pos().absX() > SP.pitchHalfLength()
         || state.ball().pos().absY() > SP.pitchHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX out of pitch" );
#endif

        return - DBL_MAX / 2.0;
    }


    //
    // set basic evaluation
    //
    // Base: ball x-position (forward = better)
    // FIX: amplify forward progress to counter the "safe back-pass" bias.
    // Previously `point = ball.x` gave 1 point per meter forward. Now we
    // use 2x multiplier so the chain prefers forward passes over lateral
    // and backward passes more strongly.
    //
    double point = state.ball().pos().x * 2.0;

    // Bonus for being close to opponent goal
    point += std::max( 0.0,
                       40.0 - ServerParam::i().theirTeamGoalPos().dist( state.ball().pos() ) );

    // Penalty for being in own defensive third (discourage back-passes
    // that leave the ball deep in our half)
    if ( state.ball().pos().x < -25.0 )
    {
        point -= ( -25.0 - state.ball().pos().x ) * 1.5;
    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "(eval) ball pos (%f, %f)",
                  state.ball().pos().x, state.ball().pos().y );

    dlog.addText( Logger::ACTION_CHAIN,
                  "(eval) initial value (%f)", point );
#endif

    //
    // add bonus for goal, free situation near offside line
    //
    // OPTIMIZED: use state.theirPlayers() (returns const reference, no
    // heap allocation, no container copy) instead of
    // state.getPlayerCont( new OpponentOrUnknownPlayerPredicate( state.ourSide() ) )
    // which allocated a predicate object and copied all opponents into a new
    // container on every call (up to 500 times per cycle).
    // theirPlayers() returns the exact type can_shoot_from expects
    // (const AbstractPlayerCont &) and is also more correct: it contains
    // only confirmed opponents, not "unknown" players.
    //
    if ( FieldAnalyzer::can_shoot_from
         ( holder->unum() == state.self().unum(),
           holder->pos(),
           state.theirPlayers(),
           VALID_PLAYER_THRESHOLD ) )
    {
        point += 1.0e+6;
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) bonus for goal %f (%f)", 1.0e+6, point );
#endif

        if ( holder_unum == state.self().unum() )
        {
            point += 5.0e+5;
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "(eval) bonus for goal self %f (%f)", 5.0e+5, point );
#endif
        }
    }

    //
    // support structure: reward having nearby teammates
    // ACTUAL tactical roles (via TacticalContext, NOT hardcoded unum ranges)
    //
    {
        double support_value = 0.0;
        const PredictPlayerPtrCont & our_players = state.ourPlayers();
        for ( size_t i = 0; i < our_players.size(); ++i )
        {
            if ( our_players[i]->unum() == holder_unum ) continue;
            if ( our_players[i]->unum() == 1 ) continue; // skip goalie

            const double dist = our_players[i]->pos().dist( holder->pos() );
            if ( dist >= 15.0 ) continue;

            const int mate_unum = our_players[i]->unum();
            const TacticalRole mate_role
                = ( mate_unum >= 1 && mate_unum <= 11 )
                  ? ActionChainGraph::S_teammate_roles[mate_unum]
                  : TACTICAL_NONE;

            // Role-aware support weight — higher = more valuable pass target
            switch ( mate_role )
            {
            case TACTICAL_FINISH:
                // Most dangerous: in scoring position, clear pass lane
                support_value += 3.0;
                break;

            case TACTICAL_RUNNER:
            case TACTICAL_OVERLAP:
                // Dynamic runners creating space — excellent forward targets
                support_value += 2.5;
                break;

            case TACTICAL_SUPPORT:
                // Active passing option, good for building up play
                support_value += 2.0;
                break;

            case TACTICAL_PRESSER:
            case TACTICAL_BALL_CHASER:
                // Defensive players pressing forward — they're occupied,
                // passing to them disrupts the press
                support_value += 0.5;
                break;

            case TACTICAL_COVER:
            case TACTICAL_MARK:
                // Deep defenders — poor pass target (pass backwards)
                support_value += 0.3;
                break;

            case TACTICAL_HOLD_POSITION:
            case TACTICAL_NONE:
            default:
                // Neutral / unassigned — positional fallback
                // Weight by distance: closer = slightly better option
                support_value += ( 15.0 - dist ) / 15.0 * 1.0
                                 + std::max( 0.0, 0.5 );
                break;
            }
        }
        point += support_value * 2.0;

        // isolation penalty
        if ( support_value < 1.0 )
        {
            point -= 10.0;
        }

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) support: weighted=%.1f bonus=%.1f (%.1f)",
                      support_value, support_value * 2.0, point );
#endif
    }

    //
    // forward pass lane quality: reward having teammates in forward positions
    // with clear pass lanes from the holder
    //
    // OPTIMIZED: hoist opponents reference outside the teammate loop and add
    // a squared-distance pre-filter so opponents far from the pass lane are
    // skipped before the expensive geometry projection. The previous code
    // fetched state.opponents() inside the inner block for every teammate
    // and ran the full projection for all 11 opponents unconditionally.
    //
    {
        const Vector2D goal = ServerParam::i().theirTeamGoalPos();
        const Vector2D holder_pos = holder->pos();
        const Vector2D to_goal = ( goal - holder_pos );
        const double to_goal_len = to_goal.r();

        if ( to_goal_len > 1.0 )
        {
            const Vector2D goal_dir = to_goal / to_goal_len;

            // Hoist opponents reference outside the teammate loop — this is a
            // const reference so there is no copy, but fetching it once avoids
            // repeated method calls.
            const rcsc::PlayerCont & opps = state.opponents();

            const PredictPlayerPtrCont & our_players = state.ourPlayers();
            for ( size_t i = 0; i < our_players.size(); ++i )
            {
                if ( our_players[i]->unum() == holder_unum ) continue;
                if ( our_players[i]->unum() == 1 ) continue;

                const Vector2D mate_pos = our_players[i]->pos();
                const Vector2D to_mate = mate_pos - holder_pos;
                const double mate_dist = to_mate.r();

                if ( mate_dist < 5.0 || mate_dist > 30.0 ) continue;

                // Check forward-ness: dot product with goal direction
                const double dot = ( to_mate.x * goal_dir.x + to_mate.y * goal_dir.y )
                                   / mate_dist;

                if ( dot > 0.5 && mate_pos.x > holder_pos.x + 3.0 )
                {
                    // Forward pass lane: check if blocked by opponents
                    bool lane_clear = true;
                    const Vector2D lane_dir = to_mate / mate_dist;

                    // Pre-filter threshold: an opponent can only block the lane
                    // if it is within (mate_dist + 3.0) of the holder.
                    const double lane_block_dist = mate_dist + 3.0;
                    const double lane_block_dist2 = lane_block_dist * lane_block_dist;

                    for ( rcsc::PlayerCont::const_iterator o = opps.begin();
                          o != opps.end(); ++o )
                    {
                        const Vector2D to_opp = o->pos() - holder_pos;

                        // Squared-distance pre-filter: skip opponents too far
                        // to be in the pass lane (avoids the projection math
                        // for the majority of opponents).
                        if ( to_opp.r2() > lane_block_dist2 ) continue;

                        const double proj = to_opp.x * lane_dir.x + to_opp.y * lane_dir.y;

                        if ( proj > 0.0 && proj < mate_dist )
                        {
                            // Opponent is between holder and teammate along the lane
                            const Vector2D closest_on_lane = holder_pos + lane_dir * proj;
                            if ( closest_on_lane.dist( o->pos() ) < 3.0 )
                            {
                                lane_clear = false;
                                break;
                            }
                        }
                    }

                    if ( lane_clear )
                    {
                        point += 3.0 * dot;
                    }
                }
            }
        }
    }

    //
    // opponent pressure: penalize positions surrounded by opponents
    //
    {
        int nearby_opps = 0;
        const rcsc::PlayerCont & opps = state.opponents();
        for ( rcsc::PlayerCont::const_iterator o = opps.begin();
              o != opps.end(); ++o )
        {
            if ( o->pos().dist( holder->pos() ) < 8.0 )
            {
                ++nearby_opps;
            }
        }
        point -= nearby_opps * 3.0;

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) pressure: nearby_opps=%d penalty=%.1f (%.1f)",
                      nearby_opps, nearby_opps * 3.0, point );
#endif
    }

    //
    // role-aware evaluation adjustment
    // Read the holder's tactical role from the ActionChainGraph static
    // and apply scoring biases that encourage the chain to prefer actions
    // consistent with the holder's role.
    //
    {
        const TacticalRole role = ActionChainGraph::S_current_holder_role;

        switch ( role )
        {
        case TACTICAL_FINISH:
            // TERMINATOR: boost states where the ball is deep in the
            // attacking third (close to goal). Encourages shooting or
            // advancing into the box rather than recycling possession.
            if ( state.ball().pos().x > 30.0 )
            {
                point += 5.0;
            }
            break;

        case TACTICAL_RUNNER:
            // RUNNER: boost states where the ball has advanced
            // significantly from the current holder position. Encourages
            // forward dribbling/passing over lateral/safe play.
            point += std::max( 0.0, state.ball().pos().x - holder->pos().x ) * 0.5;
            break;

        case TACTICAL_SUPPORT:
            // SUPPORT: boost states with multiple nearby teammates
            // (safe passing networks). Encourages ball retention over
            // risky long balls.
            {
                const PredictPlayerPtrCont & our_players = state.ourPlayers();
                int nearby_mates = 0;
                for ( size_t i = 0; i < our_players.size(); ++i )
                {
                    if ( our_players[i]->unum() == holder_unum ) continue;
                    if ( our_players[i]->unum() == 1 ) continue;
                    if ( our_players[i]->pos().dist( state.ball().pos() ) < 12.0 )
                    {
                        ++nearby_mates;
                    }
                }
                point += nearby_mates * 1.5;
            }
            break;

        case TACTICAL_HOLD_POSITION:
            // CONSERVATIVE: slight penalty for high-risk positions
            // (ball deep in own half surrounded by opponents). Encourages
            // safe clearance rather than risky dribbling from the back.
            if ( state.ball().pos().x < -20.0 )
            {
                const rcsc::PlayerCont & opps = state.opponents();
                for ( rcsc::PlayerCont::const_iterator o = opps.begin();
                      o != opps.end(); ++o )
                {
                    if ( o->pos().dist( state.ball().pos() ) < 5.0 )
                    {
                        point -= 3.0;
                        break;
                    }
                }
            }
            break;

        default:
            // TACTICAL_NONE, TACTICAL_BALL_CHASER, TACTICAL_PRESSER,
            // TACTICAL_COVER, TACTICAL_OVERLAP, TACTICAL_MARK:
            // No role-specific adjustment — use the base evaluation.
            break;
        }
    }

    return point;
}
