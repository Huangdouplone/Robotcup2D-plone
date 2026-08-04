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

/*
 * 文件：sample_field_evaluator.h
 * 作用：声明示例场域评估器类 SampleFieldEvaluator，实现 FieldEvaluator 接口。
 * 该类是动作链系统的核心组件，负责评估动作链执行后得到的预测场上状态的优劣，
 * 为动作选择提供评分依据。
 */
// English: File: sample_field_evaluator.h. Purpose: declares the example field evaluator class SampleFieldEvaluator, implementing the FieldEvaluator interface. This class is a core component of the action chain system, responsible for evaluating the quality of the predicted field state produced after executing an action chain, providing a scoring basis for action selection.
/////////////////////////////////////////////////////////////////////

#ifndef SAMPLE_FIELD_EVALUATOR_H
#define SAMPLE_FIELD_EVALUATOR_H

#include "field_evaluator.h"
#include "predict_state.h"

#include <vector>

namespace rcsc {
class AbstractPlayerObject;
class Vector2D;
}

class ActionStatePair;

class SampleFieldEvaluator
    : public FieldEvaluator {
private:

public:
    SampleFieldEvaluator();

    virtual
    ~SampleFieldEvaluator();

    virtual
    double operator()( const PredictState & state,
                       const std::vector< ActionStatePair > & path ) const;

    /*!
      \brief convert an absolute state score to a probability via sigmoid
      中文：将绝对状态分通过 sigmoid 转换为概率（Phase 2.2 概率语义接口，
      供后续 ML 集成使用；当前不参与链评分排序）
      \param absolute_score raw evaluator score 中文：评估器原始分
      \return probability in (0, 1) 中文：概率值（0-1）
    */
    static
    double convertToProbability( double absolute_score );
};

#endif
