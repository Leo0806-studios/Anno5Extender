#include "GlobalStorage.h"

A5Ext::Logger& Anno5ImguiInterface::GetLogger()
{
	static   A5Ext::Logger logger = A5Ext::Logger::Create("Anno5ImguiInterface");
	return logger;
}
