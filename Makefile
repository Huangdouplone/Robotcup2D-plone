
include init.mk
include config.mk

first: all

include $(SUBMAKE)

Rcsc_Deps		+=	$(patsubst %.o, %.d, $(Rcsc_Obj))
Player_Deps	+=	$(patsubst %.o, %.d, $(Player_Obj))
Coach_Deps		+=	$(patsubst %.o, %.d, $(Coach_Obj))
Trainer_Deps	+=	$(patsubst %.o, %.d, $(Trainer_Obj))

-include $(Rcsc_Deps)
-include $(Player_Deps)
-include $(Coach_Deps)
-include $(Trainer_Deps)


all: $(config_target) \
				   $(player_target) $(coach_target) $(trainer_target) \
				   disguise \
				   deploy_sync

#-------------------------------------------------------------------#
#  构建期配置编码：编译宿主端编码工具并对 data/ 运行时配置原地编码
#  （开源档，算法与 rcsc/common/file_codec.cpp 读取端一致并公开）。
#  幂等：已是编码格式的文件自动跳过，重复 make 不二次编码。
#  编码范围 = data/ 下全部配置文件（通配，含无读取者文件；读取端透明双兼容）。
#  make 结束后部署树内零明文配置。start 等启动脚本保持可执行明文，不在编码范围。
#-------------------------------------------------------------------#

Encoder_Target	:= file_encoder
Disguise_Files	:= $(wildcard data/*.conf) \
				   $(wildcard data/formations-dt/*.conf)

$(Encoder_Target): tools/file_encoder.cpp
	$(CXX) -O2 -Wall -o $@ $<

disguise: $(Encoder_Target)
	@./$(Encoder_Target) $(Disguise_Files)
	@echo ""
	@echo "### Config disguise done! ###"
	@echo ""


###----------------------------------------------------------------###
#  部署同步（make 收尾）：编码后的 data 与启动脚本同步进部署目录
#  $(Dst_Path)（上级 Agent-EXE），二进制由编译规则直接产出于同处。
#  make 结束 = 部署面即全密文态；部署面一律取自 make 产物，
#  禁止手工从源码包拷 data。
###----------------------------------------------------------------###

deploy_sync: disguise
	@mkdir -p $(Dst_Path)/data/formations-dt
	@cp -f data/*.conf $(Dst_Path)/data/
	@cp -f data/formations-dt/*.conf $(Dst_Path)/data/formations-dt/
	@cp -f data/start.tpl $(Dst_Path)/
	@if [ ! -f $(Dst_Path)/start ]; then cp -f data/start $(Dst_Path)/start; fi
	@echo ""
	@echo "### Deploy synced (data = ciphertext) ###"
	@echo ""

$(player_target): $(Rcsc_Obj)  $(Player_Obj)
	$(CXX) -L. -o  $@  $^

	@echo ""
	@echo "### Bulid Player success! ###"
	@echo ""

$(coach_target): $(Rcsc_Obj) $(Coach_Obj)
	$(CXX) -L. -o  $@  $^

	@echo ""
	@echo "### Bulid Coach success! ###"
	@echo ""


$(trainer_target): $(Rcsc_Obj)  $(Trainer_Obj)
	$(CXX) -L. -o  $@  $^

	@echo ""
	@echo "### Bulid Trainer success! ###"
	@echo ""






$(config_target): $(config_deps)


clean: cleansrc

distclean cleanall:
	@rm -rf $(Dst_ObjPath) $(Dst_Path) $(Rcsc_lib)
	@echo ""
	@echo "clean finish!"
	@echo ""

cleansrc: cleandata
	@rm -rf $(player_target) $(coach_target) $(trainer_target) $(Dst_SrcObj)
	@rm -rf $(Dst_Path)/$(Rcsc_lib) $(Dst_Path)
	@rm -rf $(Encoder_Target)
	@echo ""
	@echo "clean src finish!"
	@echo ""

.PHONY: all clean distclean cleanall cleansrc cleandata disguise deploy_sync


#End of Makefile
