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

#ifndef PARAM_ENGINE_H
#define PARAM_ENGINE_H

namespace rcsc {
class WorldModel;
}

/*!
  \class ParamEngine
  \brief dynamic parameter tuning engine (WrightEagle Phase 4.2)
  中文：动态参数调整引擎（WrightEagle 融合主线 Phase 4.2）
*/
class ParamEngine {
public:

    /*!
      \brief parameter set
      中文：参数集
    */
    struct ParamSet {
        double aggression;           // 激进度 (0-1)
        double defense_line_anchor;  // 防线锚点系数 (0-1)
        double press_distance;       // 逼抢距离 (m)
        double shoot_distance;       // 射门距离 (m)

        ParamSet()
            : aggression( 0.5 )
            , defense_line_anchor( 0.5 )
            , press_distance( 8.0 )
            , shoot_distance( 22.0 )
          { }
    };

private:

    //! current parameter set
    // 中文：当前参数集
    ParamSet M_current;

    // private constructor (singleton)
    ParamEngine();

    // no copy
    ParamEngine( const ParamEngine & );
    ParamEngine & operator=( const ParamEngine & );

public:

    /*!
      \brief singleton accessor
      中文：单例访问
    */
    static
    ParamEngine & instance();

    /*!
      \brief update parameters based on game state
      中文：根据比赛状态更新参数
    */
    void update( const rcsc::WorldModel & wm );

    /*!
      \brief get current parameter set
      中文：获取当前参数集
    */
    const ParamSet & current() const { return M_current; }

    /*!
      \brief reset to default parameters
      中文：重置为默认参数
    */
    void reset();
};

#endif
