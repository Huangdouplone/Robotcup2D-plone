// -*-c++-*-

/*!
  \file formation_coordinator.h
  \brief 阵型协调器 — 追踪全队角色偏移，检测空位，计算填补偏移
*/

/////////////////////////////////////////////////////////////////////

#ifndef FORMATION_COORDINATOR_H
#define FORMATION_COORDINATOR_H

#include <string>
#include <cstring>

namespace rcsc {
class WorldModel;
class Vector2D;
}

enum TacticalRole;

/*-------------------------------------------------------------------*/
/*!
  \class FormationCoordinator
  \brief 单例阵型协调器

  在每个周期被 sample_player 和各角色 doMove 调用，追踪全部 11 名
  球员的战术角色和阵型偏移。通过 WorldModel 本地感知队友位置（阶段 A），
  检测因角色偏移造成的阵型空位，计算填补偏移。

  阶段 B 将引入 say/hear 通信，用队友主动广播的偏移替代本地感知。

  使用方法:
  \code
    // Called at the start of actionImpl
    // 中文：在 actionImpl 开头调用
    FormationCoordinator::instance().beginCycle( wm );

    // Called in role_*.cpp doMove
    // 中文：在 role_*.cpp doMove 中调用
    FormationCoordinator::instance().updateSelf( wm, unum, role, formation_pos );
  \endcode
*/
class FormationCoordinator {
public:
    // --- Constants ---
    // 中文：─── 常量 ───
    static constexpr double GAP_THRESHOLD = 8.0;
    // Offset beyond this counts as open space
    // 中文：偏移超过此值视为空位
    static constexpr double MAX_FILL_OFFSET = 8.0;
    // Max fill offset
    // 中文：填补偏移上限

    static FormationCoordinator & instance();

    /*!
      \brief 每周期初始化 — 用 WorldModel 刷新所有队友状态
      \param wm 当前世界模型
    */
    void beginCycle( const rcsc::WorldModel & wm );

    /*!
      \brief 上报自己的角色和阵型偏移
      \param wm 世界模型
      \param self_unum 球员号码
      \param role 当前战术角色
      \param formation_pos 阵型文件给出的基准位置
    */
    void updateSelf( const rcsc::WorldModel & wm,
                     int self_unum,
                     TacticalRole role,
                     const rcsc::Vector2D & formation_pos );

    /*!
      \brief 获取协调偏移 — 检测空位并返回填补向量
      \param self_unum 球员号码
      \param wm 世界模型
      \return 填补偏移向量 (0,0) 表示无需填补

      当检测到某队友的阵型位空出（偏移 > GAP_THRESHOLD），
      且自己是最近的合适填补者时，返回朝向空位的偏移（≤MAX_FILL_OFFSET）
    */
    rcsc::Vector2D getCoordinationOffset( int self_unum,
                                          const rcsc::WorldModel & wm ) const;

    /*!
      \brief 全队阵型完整度 (0.0~1.0)
      1.0 = 全队完美保持阵型，0.0 = 全队散架
    */
    double formationIntegrity() const;

    /*!
      \brief 查询某球员的当前战术角色（从状态表中读取）
    */
    TacticalRole getPlayerRole( int unum ) const;

    /*!
      \brief 查询某球员的当前偏移量
    */
    rcsc::Vector2D getPlayerDeviation( int unum ) const;

    /*!
      \brief 用本地感知估计某队友的偏移
    */
    rcsc::Vector2D estimateTeammateDeviation( int unum,
                                               const rcsc::WorldModel & wm ) const;

    /*!
      \brief 获取角色持续时间（从 TacticalContext 中查询）
    */
    int getRoleDuration( int unum ) const;

    /*!
      \brief 获取自己的角色状态编码（阶段B通信协议，5字节荷载）
      \return 5字节字符串，格式：[role(1)][dev_x_int16(2)][dev_y_int16(2)]
    */
    const std::string & getSelfRoleStatus() const
      {
          return M_self_role_status;
      }

    /*!
      \brief 处理收到的角色状态消息（从 audioMemory::freeMessage() 读取）
      \param wm 世界模型
    */
    void processReceivedStatus( const rcsc::WorldModel & wm );

private:
    FormationCoordinator();
    FormationCoordinator( const FormationCoordinator & );
    const FormationCoordinator & operator=( const FormationCoordinator & );

    struct Slot {
        int unum;
        TacticalRole role;
        rcsc::Vector2D formation_pos;
        // Formation base position
        // 中文：阵型基准位
        rcsc::Vector2D actual_pos;
        // Current perceived position
        // 中文：当前感知位置
        rcsc::Vector2D deviation;
        // actual - formation
        // 中文：实际值 - 阵型
        long last_update_cycle;
        bool is_valid;
        // Whether this slot data is valid
        // 中文：该槽位数据是否有效
    };

    Slot M_slots[12];   // [1..11]

    long M_current_cycle;

    std::string M_self_role_status;
    // own role-state encoding (5 bytes, phase B communication)
    // 中文：自己的角色状态编码（5字节，阶段B通信）

    // Internal open-space detection
    // 中文：内部空位检测
    bool isSlotVacated( int unum ) const;

    // Find best filler
    // 中文：找最佳填补者
    int findBestFiller( int vacated_unum,
                        const rcsc::WorldModel & wm ) const;

    // Compute formation adjacency (0.0~1.0)
    // 中文：计算阵型相邻性 (0.0~1.0)
    static double formationAdjacency( int unum_a, int unum_b );
};

#endif
