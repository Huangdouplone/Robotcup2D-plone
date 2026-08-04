// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team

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

#ifndef ACTGEN_THROUGH_PASS_H
#define ACTGEN_THROUGH_PASS_H

#include "action_generator.h"

#include <vector>

class ActionStatePair;
class PredictState;

namespace rcsc {
class WorldModel;
}

/*!
  \class ActGen_ThroughPass
  \brief through-pass action generator (WrightEagle fusion mainline Phase 3.2)
  中文：直塞动作生成器（WrightEagle 融合主线 Phase 3.2）。
  生成穿透对手防线的直塞候选：沿估算的对方防线采样接球点，
  选择距离合适且传球线路畅通的队友作为接球者。
*/
class ActGen_ThroughPass
    : public ActionGenerator {

public:

    ActGen_ThroughPass();

    virtual
    ~ActGen_ThroughPass();

    /*!
      \brief generate through-pass candidates
      中文：生成直塞候选
    */
    virtual
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & wm,
                   const std::vector< ActionStatePair > & path ) const;

};

#endif
