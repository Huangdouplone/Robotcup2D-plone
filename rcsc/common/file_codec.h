// -*-c++-*-

/*!
  \file file_codec.h
  \brief 配置文件读取入口（研发版，内部实现，不公开）
  中文：对外仅声明 load_text_file。研发版解码器源码只存在于
       内部优势分支，不进入开源 main，不出现在任何对外发布物。
       接口与开源版完全一致，可互换。
*/

#ifndef RCSC_COMMON_FILE_CODEC_H
#define RCSC_COMMON_FILE_CODEC_H

#include <string>

namespace rcsc {

/*!
  \brief 读取配置文件全文（编码/明文对调用方透明）
  中文：成功时 out = 全文（已还原或原文），失败返回 false。
       解码失败（完整性门不过）同样返回 false，不区分原因。
  \param file_path 配置文件路径
  \param out      输出：文件全文
  \return 是否成功读取
*/
bool
load_text_file( const std::string & file_path,
                std::string & out );

}

#endif
