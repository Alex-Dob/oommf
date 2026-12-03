#include "ext.h"
#include "exterror.h"

////////////////////////////////////////////////////////////////////////
// Oxs_ExtError object.  Don't inline these, because some
// compilers (e.g., egcs 2.91.66 on Linux/AXP) slurp up a
// lot of memory processing the string template operations.
Oxs_ExtError::Oxs_ExtError(const char* errmsg)
  : msg(std::string("Oxs_Ext ERROR: ") + std::string(errmsg)) {}

Oxs_ExtError::Oxs_ExtError(const std::string& errmsg)
  : msg(std::string("Oxs_Ext ERROR: ") + errmsg) {}

Oxs_ExtError::Oxs_ExtError(const Oxs_Ext* obj,const char* errmsg)
  : msg(std::string("Oxs_Ext ERROR in object ")
        + std::string(obj->InstanceName())
        + std::string(": ") + std::string(errmsg)) {}

Oxs_ExtError::Oxs_ExtError(const Oxs_Ext* obj,const std::string& errmsg)
  : msg(std::string("Oxs_Ext ERROR in object ")
        + std::string(obj->InstanceName())
        + std::string(": ") + errmsg) {}

Oxs_ExtError::Oxs_ExtError(const Oxs_Ext* obj,const std::string& errmsg,
                           const char* filename,int lineno)
  : msg(std::string("Oxs_Ext ERROR in object ")
        + std::string(obj->InstanceName())
        + std::string(" in file ")
        + std::string(filename)
        + std::string(" at line ")
        + std::to_string(lineno)
        + std::string(": ") + errmsg) {}

void Oxs_ExtError::Prepend(const std::string& prefix) { msg = prefix + msg; }
void Oxs_ExtError::Postpend(const std::string& suffix) { msg += suffix; }
