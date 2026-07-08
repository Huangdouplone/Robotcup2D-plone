// -*-c++-*-

/*!
  \file action_chain_holder.h
  \brief holder of calculated chain action Source File
*/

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

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "action_chain_holder.h"
#include "../tactical_context.h"
#include <rcsc/player/world_model.h>
#include <rcsc/player/self_object.h>
#include <rcsc/player/player_object.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!

 */
ActionChainHolder::ActionChainHolder()
    : M_graph(),
      M_evaluator(),
      M_generator()
{

}

/*-------------------------------------------------------------------*/
/*!

 */
ActionChainHolder &
ActionChainHolder::instance()
{
    static ActionChainHolder s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!

 */
const
ActionChainHolder &
ActionChainHolder::i()
{
    return instance();
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::setFieldEvaluator( const FieldEvaluator::ConstPtr & evaluator )
{
    M_evaluator = evaluator;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::setActionGenerator( const ActionGenerator::ConstPtr & generator )
{
    M_generator = generator;
}

/*-------------------------------------------------------------------*/
/*!

 */
FieldEvaluator::ConstPtr
ActionChainHolder::fieldEvaluator() const
{
    return M_evaluator;
}

/*-------------------------------------------------------------------*/
/*!

 */
ActionGenerator::ConstPtr
ActionChainHolder::actionGenerator() const
{
    return M_generator;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::update( const WorldModel & wm )
{
    static GameTime s_update_time( 0, 0 );
    static FieldEvaluator::ConstPtr s_update_evaluator;
    static ActionGenerator::ConstPtr s_update_generator;

    if ( s_update_time == wm.time()
         && s_update_evaluator == M_evaluator
         && s_update_generator == M_generator )
    {
        return;
    }
    s_update_time = wm.time();
    s_update_evaluator = M_evaluator;
    s_update_generator = M_generator;

    // Determine the ball holder's tactical role for role-aware evaluation.
    // The holder is either self (if kickable) or the kickable teammate.
    TacticalRole holder_role = TACTICAL_NONE;
    int holder_unum = -1;

    if ( wm.self().isKickable() )
    {
        holder_unum = wm.self().unum();
    }
    else if ( wm.existKickableTeammate()
              && ! wm.teammatesFromBall().empty() )
    {
        // The teammate nearest to the ball is the holder
        holder_unum = wm.teammatesFromBall().front()->unum();
    }

    if ( holder_unum > 0 )
    {
        holder_role = TacticalContext::instance().evaluate( wm, holder_unum );
    }

    // Populate teammate roles for role-aware field evaluation.
    // Each player's current TacticalContext role is cached in the static
    // S_teammate_roles array so evaluate_state() can replace hardcoded
    // unum-position heuristics with actual tactical role assignments.
    // Teammates not visible (stale/unseen) keep TACTICAL_NONE — the
    // evaluator treats these as neutral (TACTICAL_HOLD_POSITION weight).
    //
    // Note: unlike FormationCoordinator, this is pure local query —
    // each player independently evaluates TacticalContext, consistent
    // with HELIOS decentralized architecture.
    {
        for ( int u = 1; u <= 11; ++u )
        {
            ActionChainGraph::S_teammate_roles[u] = TACTICAL_NONE;

            // Only evaluate visible teammates + self
            if ( u == wm.self().unum() )
            {
                ActionChainGraph::S_teammate_roles[u]
                    = TacticalContext::instance().evaluate( wm, u );
            }
            else
            {
                // Check if this teammate is visible
                const AbstractPlayerObject * tm = wm.ourPlayer( u );
                if ( tm && tm->posCount() < 5 )
                {
                    ActionChainGraph::S_teammate_roles[u]
                        = TacticalContext::instance().evaluate( wm, u );
                }
            }
        }
    }

    M_graph = ActionChainGraph::Ptr( new ActionChainGraph( M_evaluator,
                                                           M_generator,
                                                           ActionChainGraph::DEFAULT_MAX_CHAIN_LENGTH,
                                                           ActionChainGraph::DEFAULT_MAX_EVALUATE_LIMIT,
                                                           holder_role ) );
    M_graph->calculate( wm );
}

/*-------------------------------------------------------------------*/
/*!

 */
const ActionChainGraph &
ActionChainHolder::graph() const
{
    return *M_graph;
}
