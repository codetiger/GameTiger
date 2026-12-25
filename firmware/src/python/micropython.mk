# Tells MicroPython where to look for the names that the module uses
SRC_USERMOD_C += $(USERMOD_DIR)/modgametiger.c $(USERMOD_DIR)/physics.c $(USERMOD_DIR)/pyrunner.c
CFLAGS_USERMOD += -I$(USERMOD_DIR)
