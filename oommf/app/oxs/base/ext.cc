/* FILE: ext.cc                 -*-Mode: c++-*-
 *
 * Base OXS extension class.  This is an abstract class.
 *
 */


#include <limits>
#include <iostream>

#include "oc.h"
#include "nb.h"

#include "director.h"
#include "ext.h"
#include "labelvalue.h"
#include "util.h"
#include "scalarfield.h"
#include "vectorfield.h"

/* End includes */

////////////////////////////////////////////////////////////////////////
// OxsExtUserOutput member functions
void
OxsExtUserOutput::LookupSource
(const char* instance_name)
{ // NB: This function assumes that member variable "director"
  // has been set.
  if(source_field==nullptr) {
    // Source field lookup hasn't been performed yet;
    // Do it now, and increment source field cache
    // request.
    std::string srcname = source_field_name; // Working copy
    if(srcname.find(':')==std::string::npos) {
      // Local reference; change to full name
      srcname.insert(0,":");
      srcname.insert(0,instance_name);
    }
    source_field =
      director->FindOutputObjectExact(srcname.c_str());
    if(source_field==nullptr) {
      // Exact match not found. Try regexp match on original
      // source_field_name (not srcname).
      source_field = director->FindOutputObject(source_field_name.c_str());
    }
    if(source_field==nullptr) {
      std::string msg = std::string("Unable to identify source field \"")
        + source_field_name + std::string("\" for user output \"")
        + name + std::string("\".");
      throw msg;
    }
    source_field_scalar = nullptr;
    source_field_threevector = nullptr;

    Oxs_FieldOutput<OC_REAL8m>* chk1v
      = dynamic_cast<Oxs_FieldOutput<OC_REAL8m>*>(source_field);
    if(chk1v != nullptr &&
       (dynamic_cast<Oxs_FieldOutputCacheControl<OC_REAL8m>*>
        (chk1v) != nullptr ||
        dynamic_cast<Oxs_SimStateFieldOutputCacheControl<OC_REAL8m>*>
        (chk1v) != nullptr)) {
      source_field_scalar = chk1v;
    } else {
      Oxs_FieldOutput<ThreeVector>* chk3v
        = dynamic_cast<Oxs_FieldOutput<ThreeVector>*>(source_field);
      if(chk3v != nullptr &&
         (dynamic_cast<Oxs_FieldOutputCacheControl<ThreeVector>*>
          (chk3v) != nullptr ||
          dynamic_cast<Oxs_SimStateFieldOutputCacheControl<ThreeVector>*>
          (chk3v) != nullptr)) {
        source_field_threevector = chk3v;
      }
    }
    if(source_field_scalar == nullptr
       && source_field_threevector == nullptr) {
      std::string msg= std::string("Source output \"")
        + source_field_name
        + std::string("\" requested by user output \"")
        + name
        + std::string("\" is not a field output object.");
      throw msg;
    }

    // Request caching on source field.  This request is
    // decremented when uo is destroyed, provided that
    // source_field is still registered with the director
    // at that time.
    source_field->CacheRequestIncrement(1);

    // If output units were not specified by user, copy value
    // from source.
    if(!units_specified) {
      std::string source_units = source_field->GetUnits();
      output.ChangeUnits(source_units);
    }

  }
}

OxsExtUserOutput::~OxsExtUserOutput()
{
  if(director!=nullptr && source_field!=nullptr
     && director->IsRegisteredOutput(source_field)) {
    // source_field pointer is apparently still valid,
    // since Oxs_Output objects are contractually obligated
    // to de-register on destruction.  Therefore, we can
    // decrement the cache request, to pair with the increment
    // that is performed when uo is linked to source_field
    // (cf. Oxs_Ext::Init()).
      source_field->CacheRequestIncrement(-1);
    }
}

////////////////////////////////////////////////////////////////////////
// Oxs_Ext member functions
Oxs_Ext::~Oxs_Ext()
{
#ifdef OC_STL_MAP_BROKEN_EMPTY_DELETE
  // Some STL implementations (MVC++ 6.0 on Windows/Alpha) have a bug
  // that causes a hang if init_strings is destroyed when
  // empty.  To work around this, we just insert a dummy element.
  init_strings[std::string("foo")] = std::string("bar");
#endif
}

Oxs_Ext::Oxs_Ext(const char* idname,Oxs_Director* dtr)
  : instanceId(idname), director(dtr) {
  director->GetMifCurrentOptions(mif_options); // Store MIF options snapshot
}

// Helper function for extended constructor (see below)
void Oxs_Ext::AddNewInitStringPair
(const std::string& key,
 const std::string& value)
{ // If key is already in init_strings, throw an exception.
  // Otherwise, add key+value to init_strings.
  std::map<std::string,std::string>::const_iterator it = init_strings.find(key);
  if(it!=init_strings.end()) {
    std::string msg = std::string("Duplicate label field \"");
    msg += key;
    msg += std::string("\" in Specify block.");
    throw Oxs_ExtError(this,msg.c_str());
  }
  init_strings[key] = value;
}

// Extended constructor with built-in argument parsing
Oxs_Ext::Oxs_Ext(const char* idname,Oxs_Director* dtr,
                 const char* argstr)
  : instanceId(idname), director(dtr)
{
  int i;

  // Store MIF options snapshot. Unset or empty "current"
  // options fall back to the MIF default values.
  director->GetMifDefaultOptions(mif_options);
  std::map<std::string,std::string> newopts;
  director->GetMifCurrentOptions(newopts);
  for(auto const& opt : newopts) {
    if(opt.second.size()>0) {
      mif_options[opt.first] = opt.second;
    }
  }

  // Use Tcl_SplitList to break argstr into components
  Nb_SplitList arglist;
  if(arglist.Split(argstr)!=TCL_OK) {
    // Input string not a valid Tcl list; Throw exception
    std::string msg = std::string("Format error in Specify block---"
                        "block is not a valid Tcl list: ");
    msg += std::string(argstr);
    throw Oxs_ExtError(this,msg.c_str());
  }
  if(arglist.Count()%2 != 0) {
    // Input string is not a list of pairs; Throw exception
    char temp_buf[1024];
    Oc_Snprintf(temp_buf,sizeof(temp_buf),
                "Format error in Specify block---"
                "block should be composed of label+value pairs,"
                " but element count is %d, which is not even: ",
                arglist.Count());
    std::string msg=std::string(temp_buf) + std::string(argstr);
    throw Oxs_ExtError(this,msg.c_str());
  }

  // How many user_outputs are requested?
  OC_INDEX uo_request = 0;
  for(i=0;i<arglist.Count();i+=2) {
    if(strcmp("user_output",arglist[i])==0) ++uo_request;
  }
  user_output.SetSize(uo_request);
  OC_INDEX uo_index = 0;

  // Fill in init_strings key-value array
  for(i=0;i<arglist.Count();i+=2) {
    std::string key = arglist[i];
    std::string value = arglist[i+1];

    // Skip "comment" key-value pairs
    if(key.compare("comment")==0) continue;

    // Expand attribute objects
    if(key.compare("attributes")==0) {
      Nb_SplitList split;
      if(split.Split(value.c_str())!=TCL_OK) {
        // Input string not a valid Tcl list; Throw exception
        std::string msg = std::string("MIF input parameter value associated"
                            " with label \"");
        msg += key;
        msg += std::string("\" is not a valid Tcl list: ");
        msg += value;
        throw Oxs_ExtError(this,msg.c_str());
      }
      std::vector<std::string> params;
      split.FillParams(params);
      Oxs_OwnedPointer<Oxs_LabelValue> attr;
      OXS_GET_EXT_OBJECT(params,Oxs_LabelValue,attr);

      // "attr" holds label-value pairs, which we now
      // place into init_strings.
      std::vector<std::string> labels;
      attr->GetLabels(labels);
      std::vector<std::string>::const_iterator it = labels.begin();
      while(it != labels.end()) {
        AddNewInitStringPair(*it,attr->GetValue(*it));
        ++it;
      }
      // "attr" is automatically cleaned up at block exit.
    } else if(key.compare("user_output")==0) {
      // User defined output
      Nb_SplitList pieces;
      if(pieces.Split(value.c_str())!=TCL_OK) {
        // Input string not a valid Tcl list; Throw exception
        std::string msg = std::string("MIF input parameter value associated"
                            " with label \"");
        msg += key;
        msg += std::string("\" is not a valid Tcl list: ");
        msg += value;
        throw Oxs_ExtError(this,msg.c_str());
      }
      if(pieces.Count()%2!=0) {
        char temp_buf[1024];
        Oc_Snprintf(temp_buf,sizeof(temp_buf),
                    "Format error in user_outputs subblock---"
                    "block should be composed of name+value pairs,"
                    " but element count is %d, which is not even.",
                    pieces.Count());
        throw Oxs_ExtError(this,temp_buf);
      }
      if(uo_index>=user_output.GetSize()) {
        throw Oxs_ExtError(this,"Programming error;"
                             " user_output array overflow.");
      }
      OxsExtUserOutput& uo = user_output[uo_index++];
      uo.director = director;
      for(int j=0;j<pieces.Count();j+=2) {
        if(strcmp("comment",pieces[j])==0) continue;
        if(strcmp("name",pieces[j])==0) {
          uo.name = pieces[j+1];
          // Newlines and carriage returns are not allowed in column
          // names.  Replace any such with blanks.
          std::size_t matchindex = 0;
          while((matchindex = uo.name.find_first_of("\n\r",matchindex))
                != std::string::npos) {
            uo.name[matchindex++] = ' ';
          }
        } else if(strcmp("source_field",pieces[j])==0) {
          uo.source_field_name = pieces[j+1];
        } else if(strcmp("select_field",pieces[j])==0) {
          Nb_SplitList tmpparams;
          if(tmpparams.Split(pieces[j+1])!=TCL_OK) {
            char temp_buf[4096];
            strncpy(temp_buf,
                    "Format error in user_output subblock---"
                    "field spec for selector is not a proper"
                    " Tcl list: ",
                    sizeof(temp_buf)-1);
            temp_buf[sizeof(temp_buf)-1]='\0'; // Safety
            size_t prefix_size = strlen(temp_buf);
            Oc_EllipsizeMessage(temp_buf+prefix_size,
                                sizeof(temp_buf)-prefix_size,
                                pieces[j+1]);
            throw Oxs_ExtError(this,temp_buf);
          }
          tmpparams.FillParams(uo.selector_init);
        } else if(strcmp("normalize",pieces[j])==0) {
          char* endptr;
          long int result = strtol(pieces[j+1],&endptr,10);
          if(endptr == pieces[j+1] || *endptr!='\0') {
            char item[4000];
            Oc_EllipsizeMessage(item,sizeof(item),pieces[j+1]);
            char temp_buf[5000];
            Oc_Snprintf(temp_buf,sizeof(temp_buf),
                        "Format error in user_output subblock---"
                        "\"normalize\" option value \"%.4000s\""
                        " is not an integer.",
                        item);
            throw Oxs_ExtError(this,temp_buf);
          }
          if(result==0) {
            uo.normalize=0;
          } else {
            uo.normalize=1;
          }
        } else if(strcmp("exclude_0_Ms",pieces[j])==0) {
          char* endptr;
          long int result = strtol(pieces[j+1],&endptr,10);
          if(endptr == pieces[j+1] || *endptr!='\0') {
            char item[4000];
            Oc_EllipsizeMessage(item,sizeof(item),pieces[j+1]);
            char temp_buf[5000];
            Oc_Snprintf(temp_buf,sizeof(temp_buf),
                        "Format error in user_output subblock---"
                        "\"exclude_0_Ms\" option value \"%.4000s\""
                        " is not an integer.",
                        item);
            throw Oxs_ExtError(this,temp_buf);
          }
          if(result==0) {
            uo.exclude_0_Ms=0;
          } else {
            uo.exclude_0_Ms=1;
          }
        } else if(strcmp("user_scaling",pieces[j])==0) {
          OC_BOOL error;
          OC_REAL8m result = Nb_Atof(pieces[j+1],error);
          if(error) {
            char item[4000];
            Oc_EllipsizeMessage(item,sizeof(item),pieces[j+1]);
            char temp_buf[5000];
            Oc_Snprintf(temp_buf,sizeof(temp_buf),
                        "Format error in user_output subblock---"
                        "\"scaling\" option value \"%.4000s\""
                        " is not a floating point value.",
                        item);
            throw Oxs_ExtError(this,temp_buf);
          }
          uo.user_scaling = result;
        } else if(strcmp("units",pieces[j])==0) {
          uo.units = pieces[j+1];
          uo.units_specified = 1;
          // Newlines and carriage returns are not allowed in unit
          // labels.  Replace any such with blanks.
          std::size_t matchindex = 0;
          while((matchindex = uo.units.find_first_of("\n\r",matchindex))
                != std::string::npos) {
            uo.units[matchindex++] = ' ';
          }
        } else {
          char item[4000];
          Oc_EllipsizeMessage(item,sizeof(item),pieces[j]);
          char temp_buf[5000];
          Oc_Snprintf(temp_buf,sizeof(temp_buf),
                      "Format error in user_output subblock---"
                      "option \"%.4000s\" is unknown.",
                      item);
          throw Oxs_ExtError(this,temp_buf);
        }
      }

      // Check that all required options have been specified
      if(uo.name.length()<1) {
        throw Oxs_ExtError(this,"Invalid user_output subblock:"
                             " required field \"name\" is"
                             " missing.");
      }
      if(uo.selector_init.size()<1) {
        throw Oxs_ExtError(this,"Invalid user_output subblock:"
                             " required field \"select_field\" is"
                             " missing.");
      }
      if(uo.source_field_name.length()<1) {
        throw Oxs_ExtError(this,"Invalid user_output subblock:"
                             " required field \"source_field\" is"
                             " missing.");
      }

      // Output object initialization and registration
      uo.output.Setup(this,InstanceName(),uo.name.c_str(),
                      uo.units.c_str(),
                      &Oxs_Ext::Fill__user_outputs_init,
                      &Oxs_Ext::Fill__user_outputs,
                      &Oxs_Ext::Fill__user_outputs_fini,
                      &Oxs_Ext::Fill__user_outputs_shares);
      uo.output.Register(director,5);

    } else {
      // Store value against key
      AddNewInitStringPair(key,value);
    }

  }

}


OC_BOOL Oxs_Ext::PreInit()
{ // NOTE: Any child that overrides the default Oxs_Ext::PreInit()
  // function should embed a call to Oxs_Ext::PreInit() for proper
  // initialization of general Oxs_Ext members (in particular,
  // user outputs).

  // Initialize user outputs
  for(OC_INDEX index=0;index<user_output.GetSize();++index) {
    try {
      user_output[index].LookupSource(InstanceName());
    } catch(std::string& msg) {
      throw Oxs_ExtError(this,msg);
    }
  }

  return 1;
}

void
Oxs_Ext::CheckInitValueParamCount(const std::string& key,OC_UINT4m count) const
{ // Throws an exception if key is not in init_strings, or if the
  // associated value is not a valid Tcl list, or if the number
  // of parameters in the value is not exactly count.
  std::map<std::string,std::string>::const_iterator it = init_strings.find(key);
  if(it==init_strings.end()) {
    std::string msg =
      std::string("MIF input block is missing specification for label \"");
    msg += key;
    msg += std::string("\"");
    throw Oxs_ExtError(this,msg.c_str());
  }
  const std::string& value = it->second;
  Nb_SplitList params;
  if(params.Split(value.c_str())!=TCL_OK) {
    // Input string not a valid Tcl list; Throw exception
    std::string msg = std::string("MIF input parameter value associated "
                        "with label \"");
    msg += key;
    msg += std::string("\" is not a valid Tcl list: ");
    msg += value;
    throw Oxs_ExtError(this,msg.c_str());
  }
  if(static_cast<OC_UINT4m>(params.Count())!=count) {
    char item[4000];
    Oc_EllipsizeMessage(item,sizeof(item),key.c_str());
    char buf[5000];
    Oc_Snprintf(buf,sizeof(buf),
                "MIF input block label \"%.4000s\" specification"
                " has %d item(s); it should have exactly %u item(s).",
                item,params.Count(),count);
    throw Oxs_ExtError(this,buf);
  }
}

OC_BOOL Oxs_Ext::HasInitValue(const std::string& key) const
{
  std::map<std::string,std::string>::const_iterator it = init_strings.find(key);
  if(it==init_strings.end()) return 0;
  return 1;
}



OC_BOOL Oxs_Ext::FindInitValue(const std::string& key,std::string& value) const
{
  std::map<std::string,std::string>::const_iterator it = init_strings.find(key);
  if(it==init_strings.end()) return 0;
  value = it->second;
  return 1;
}

OC_BOOL
Oxs_Ext::FindInitValue(const std::string& key,std::vector<std::string>& params) const
{
  std::string value;
  if(!FindInitValue(key,value)) return 0;
  Nb_SplitList split;
  if(split.Split(value.c_str())!=TCL_OK) {
    // Input string not a valid Tcl list; Throw exception
    std::string msg = std::string("MIF input parameter value associated"
                        " with label \"");
    msg += key;
    msg += std::string("\" is not a valid Tcl list: ");
    msg += value;
    throw Oxs_ExtError(this,msg.c_str());
  }
  split.FillParams(params);
  return 1;
}

void
Oxs_Ext::FindRequiredInitValue(const std::string& key,std::string& value) const
{
  if(!FindInitValue(key,value)) {
    std::string msg = std::string("Missing required field \"");
    msg += key;
    msg += std::string("\" in Specify block.");
    throw Oxs_ExtError(this,msg.c_str());
  }
}

void
Oxs_Ext::FindRequiredInitValue
(const std::string& key,
 std::vector<std::string>& params) const
{
  if(!FindInitValue(key,params)) {
    std::string msg = std::string("Missing required field \"");
    msg += key;
    msg += std::string("\" in Specify block.");
    throw Oxs_ExtError(this,msg.c_str());
  }
}

OC_REAL8m Oxs_Ext::GetRealInitValue(const std::string& key)
{
  std::string value;
  FindRequiredInitValue(key,value);
  OC_BOOL error;
  OC_REAL8m result = Nb_Atof(value.c_str(),error);
  if(error) {
    std::string msg = std::string("Value associated with MIF input label \"");
    msg += key;
    msg += std::string("\" is not a real number: ");
    msg += value;
    throw Oxs_ExtError(this,msg.c_str());
  }
  DeleteInitValue(key);
  return result;
}

OC_REAL8m Oxs_Ext::GetRealInitValue(const std::string& key,
                                 OC_REAL8m default_value)
{
  if(!HasInitValue(key)) return default_value;
  return GetRealInitValue(key);
}

ThreeVector Oxs_Ext::GetThreeVectorInitValue(const std::string& key)
{
  std::vector<std::string> value;
  FindRequiredInitValue(key,value);
  if(value.size()!=3) {
    char item[4000];
    Oc_EllipsizeMessage(item,sizeof(item),key.c_str());
    char buf[5000];
    Oc_Snprintf(buf,sizeof(buf),
                "MIF input block label \"%.4000s\" value specification"
                " has %u item(s); it should have exactly 3 item(s).",
                item,(unsigned int)value.size());
    throw Oxs_ExtError(this,buf);
  }
  ThreeVector vec;
  OC_BOOL err1,err2,err3;
  vec.x=Nb_Atof(value[0].c_str(),err1);
  vec.y=Nb_Atof(value[1].c_str(),err2);
  vec.z=Nb_Atof(value[2].c_str(),err3);
  if(err1 || err2 || err3) {
    std::string msg = std::string("MIF input block value specification"
                        " associated with label \"");
    msg += key;
    msg += std::string("\" is not a list of 3 real numbers: ");
    msg += value[0];
    msg += std::string(" ");
    msg += value[1];
    msg += std::string(" ");
    msg += value[2];
    throw Oxs_ExtError(this,msg.c_str());
  }
  DeleteInitValue(key);
  return vec;
}

ThreeVector
Oxs_Ext::GetThreeVectorInitValue(const std::string& key,
                                 const ThreeVector& default_value)
{
  if(!HasInitValue(key)) return default_value;
  return GetThreeVectorInitValue(key);
}

OC_INT4m Oxs_Ext::GetIntInitValue(const std::string& key)
{
  std::string value;
  FindRequiredInitValue(key,value);
  char* endptr;
  long int result = strtol(value.c_str(),&endptr,10);
  if(value.empty() || *endptr!='\0') {
    std::string msg = std::string("Value associated with MIF input label \"");
    msg += key;
    msg += std::string("\" is not a integer: ");
    msg += value;
    throw Oxs_ExtError(this,msg.c_str());
  }
  DeleteInitValue(key);
  return static_cast<OC_INT4m>(result);
}

OC_INT4m Oxs_Ext::GetIntInitValue(const std::string& key,
                               OC_INT4m default_value)
{
  if(!HasInitValue(key)) return default_value;
  return GetIntInitValue(key);
}

OC_UINT4m Oxs_Ext::GetUIntInitValue(const std::string& key)
{
  std::string value;
  FindRequiredInitValue(key,value);
  char* endptr;
  unsigned long int result = strtoul(value.c_str(),&endptr,10);
  if(value.empty() || *endptr!='\0') {
    std::string msg = std::string("Value associated with MIF input label \"");
    msg += key;
    msg += std::string("\" is not an unsigned integer: ");
    msg += value;
    throw Oxs_ExtError(this,msg.c_str());
  }
  DeleteInitValue(key);
  return static_cast<OC_UINT4m>(result);
}

OC_UINT4m Oxs_Ext::GetUIntInitValue(const std::string& key,
                               OC_UINT4m default_value)
{
  if(!HasInitValue(key)) return default_value;
  return GetUIntInitValue(key);
}

std::string Oxs_Ext::GetStringInitValue(const std::string& key)
{
  std::string value;
  FindRequiredInitValue(key,value);
  DeleteInitValue(key);
  return value;
}

std::string Oxs_Ext::GetStringInitValue(const std::string& key,
                                   const std::string& default_value)
{
  if(!HasInitValue(key)) return default_value;
  return GetStringInitValue(key);
}

void
Oxs_Ext::GetRealVectorInitValue
(const std::string& key,
 std::vector<OC_REAL8m>& values)
{ // The value associated with key should be a list of real values.
  // This function converts the value into a vector of OC_REAL8m's,
  // stores the results in export values, and removes the key-value
  // pair from init_strings.  Throws an exception if key in not in
  // init_strings, of if the value cannot be completely converted to
  // OC_REAL8m's.  Note: A blank or empty value string returns an
  // empty values vector and is not considered an error.
  std::vector<std::string> strvals;
  FindRequiredInitValue(key,strvals);
  values.clear();
  std::vector<std::string>::const_iterator it = strvals.begin();
  while(it != strvals.end()) {
    OC_BOOL error;
    values.push_back(Nb_Atof(it->c_str(),error));
    if(error) {
      std::string msg = std::string("Entry \"");
      msg += *it;
      msg += std::string("\" in value list for value \"");
      msg += key;
      msg += std::string("\" is not a REAL value.");
      throw Oxs_ExtError(this,msg.c_str());
    }
    ++it;
  }
  DeleteInitValue(key);
}

void
Oxs_Ext::GetRealVectorInitValue
(const std::string& key,
 OC_UINT4m length,
 std::vector<OC_REAL8m>& values)
{ // The value associated with key should be a list of "length"
  // real values.  This function converts the value into a vector
  // of OC_REAL8m's, stores the results in export values, and
  // removes the key-value pair from init_strings.  Throws an
  // exception if key in not in init_strings, of if any of the
  // values cannot be completely converted to a OC_REAL8m, or if the
  // parameter list associated with key does not have "length"
  // entries.
  GetRealVectorInitValue(key,values);
  if(values.size()!=length) {
    char item[4000];
    Oc_EllipsizeMessage(item,sizeof(item),key.c_str());
    char buf[5000];
    Oc_Snprintf(buf,sizeof(buf),
                "Value for label \"%.4000s\" in Specify block"
                " has wrong number of elements:"
                " %u (should be %u)", item,
                (unsigned int)values.size(),(unsigned int)length);
    throw Oxs_ExtError(this,buf);
  }
}


// Group expand/noexpand escape keys
static const char* OXSEXT_EXPAND_KEY   = ":expand:";
static const char* OXSEXT_NOEXPAND_KEY = ":noexpand:";

static void ExpandList(const std::vector<std::string>& grouped_list,
                       std::vector<std::string>& expanded_list) {
  // The grouped_list import to ExpandList must be a proper
  // grouped list, i.e., it must have at least 2 elements,
  // and the last element must be a positive integer.
  //  ExpandList will examine each element to see if it is
  // also a proper grouped list, and if so make a recursive
  // call to expand out the element.  An element is identified
  // as grouped list if it is a list with at least 2 elements,
  // and the last element is an integer.  For escape purposes,
  // if the last element of a sublist is the string ":noexpand:",
  // then that element is removed and the rest of the sublist
  // is used without expansion.

  if(&grouped_list == &expanded_list) {
    OXS_THROW(Oxs_BadParameter,
              std::string("Inputs to ExpandList must be "
                     "distinct std::vector<std::string>'s"));
  }

  // Check size of group_list
  std::vector<std::string>::size_type size = grouped_list.size();
  if(size<2) {
    std::string msg = std::string("Invalid grouped list in ExpandList(),"
                        " fewer than 2 elements: ");
    if(size<1) msg += std::string("{<empty list>}");
    else       msg += grouped_list[0];
    OXS_THROW(Oxs_BadParameter,msg);
  }

  // Extract and check group count
  const char* countstr=grouped_list[size-1].c_str();
  char* endptr;
  long int group_count = strtol(countstr,&endptr,10);
  if(countstr[0]=='\0' || *endptr!='\0' || group_count<1) {
    std::string msg = std::string("Invalid group count in ExpandList(): ");
    msg += Nb_MergeList(&grouped_list);
    OXS_THROW(Oxs_BadParameter,msg);
  }

  // Fill dummy_list with one copy of grouped_list
  Nb_SplitList check_list;
  std::vector<std::string>::size_type index;
  std::vector<std::string> subgroup;
  std::vector<std::string> tmplist;
  std::vector<std::string> dummy_list;
  for(index=0; index<size-1; index++) {
    if(check_list.Split(grouped_list[index].c_str())!=TCL_OK) {
      std::string msg = std::string("Sublist is not a valid Tcl list: ");
      msg += grouped_list[index];
      OXS_THROW(Oxs_BadData,msg);
    }
    OC_INDEX check_list_size = check_list.Count();
    if(check_list_size<2) {
      // Single item
      dummy_list.push_back(grouped_list[index]);
    } else {
      const char* lastitem = check_list[check_list_size-1];
      if(strcmp(lastitem,OXSEXT_NOEXPAND_KEY)==0) {
        // Escape out of recursion.  Throw out trailing
        // OXSEXT_NOEXPAND_KEY element.
        for(OC_INDEX subindex=0;subindex<check_list_size-1;subindex++) {
          dummy_list.push_back(check_list[subindex]);
        }
      } else {
        // See if last item is a positive integer
        char* subendptr;
        long int subgroup_count = strtol(lastitem,&subendptr,10);
        if(lastitem[0]=='\0' || *subendptr!='\0' || subgroup_count<1) {
          // Last item is not a positive integer, so treat
          // whole sublist as a single element.
          dummy_list.push_back(grouped_list[index]);
        } else {
          // Sub-group. Make recursive call
          check_list.FillParams(subgroup);
          ExpandList(subgroup,tmplist); // <<< RECURSIVE CALL >>>
          dummy_list.insert(dummy_list.end(),
                            tmplist.begin(),tmplist.end());
        }
      }
    }
  }

  // Make requested number (group_count) of copies
  expanded_list.clear();
  expanded_list.reserve(group_count*dummy_list.size());
  for(long int copy_number=0; copy_number<group_count; copy_number++) {
    expanded_list.insert(expanded_list.end(),
                         dummy_list.begin(),
                         dummy_list.end());
  }
}

void
Oxs_Ext::GetGroupedStringListInitValue
(const std::string& key,
 std::vector<std::string>& expanded_list)
{
  // The value associated with key should be a grouped list of strings.
  // This function loads the strings into the export std::vector<string>
  // expanded_list, and removes the key-value pair from init_strings.
  // An exception is thrown if key in not in init_strings, if the
  // associated value does not contain at least one element, of if there
  // is a structural problem with the grouped list.  If the associated
  // value is a list of at least 2 elements, and if the last element is
  // ":expand:", then that last element is pitched and the remainder is
  // expanded as a grouped sublist.  Grouped sublists have the form
  // {x1 x2 ... xn R} where x1 through xn are strings, and R is an
  // integer repeat count.  The sublists are expanded recursively, so,
  // i.e., xi can also be either an individual value or a grouped
  // sublist of the same form.  As an example, the value "fred {barney
  // {wilma betty 3} 2} :expand:" would be expanded into "fred barney
  // wilma betty wilma betty wilma betty barney wilma betty wilma betty
  // wilma betty".  Note that there is no group count expected or
  // allowed at the top level, i.e., to get the expanded list "fred
  // fred fred" an extra level of grouping is necessary, i.e.,
  // "{fred 3} :expand:" is correct, not "fred 3 :expand:".
  //   If a sublist element has embedded spaces, and the last bit can be
  // interpreted as an integer, then the algorithm outlined above will
  // cause the sublist to be improperly expanded.  For example, consider
  // the flat list "{fred 3} {fred 3}".  This is *not* equivalent to the
  // grouped list "{{fred 3} 2} :expand:", because as a result of
  // recursive expansion, the latter expands into "fred fred fred fred
  // fred fred".  To disable recursive expansion use the ":noexpand:"
  // keyword in the repeat count location.  The proper grouped list
  // representation of "{fred 3} {fred 3}" is
  //             "{{{fred 3} :noexpand:} 2} :expand:"
  // The ":noexpand:" keyword may also be used at the top-level to force
  // a flat, i.e., unexpanded list.  As explained above, no-expansion is
  // the default, but ":noexpand:" can be used to handle the situation
  // where a flat list by chance has ":expand:" as the last element.  The
  // ":noexpand:" keyword may be safely added to any flat list, which also
  // protects against accidental eating of a chance ":noexpand:" last
  // element in a flat list.  This is mainly useful in lists generated
  // by code from unknown input.

  std::vector<std::string> strvals;
  FindRequiredInitValue(key,strvals);
  if(strvals.empty()) {
    std::string msg = std::string("Value for label \"");
    msg += key;
    msg += std::string("\" in Specify block is an empty list.");
    throw Oxs_ExtError(this,msg.c_str());
  }

  // Is this a grouped list?
  if(strvals.size()<2 || strvals.back().compare(OXSEXT_EXPAND_KEY)!=0) {
    // Flat list.  If last element is OXSEXT_NOEXPAND_KEY, remove it.
    if(strvals.back().compare(OXSEXT_NOEXPAND_KEY)==0) {
      strvals.pop_back();
    }
    swap(expanded_list,strvals);
  } else {
    // Grouped list.  Replace OXSEXT_EXPAND_KEY keyword with the
    // implicit full string group count of 1.
    strvals.back() = std::string("1");

    // Expand
    try {
      ExpandList(strvals,expanded_list);
    } catch (Oxs_Exception& errmsg) {
      std::string msg = std::string("Error expanding group structure for label \"");
      msg += key;
      msg += std::string("\": ");
      msg += std::string(errmsg.MessageType());
      msg += std::string(":\n");
      msg += errmsg.MessageText();
      throw Oxs_ExtError(this,msg.c_str());
    }
  }

  DeleteInitValue(key);
}

void
Oxs_Ext::GetGroupedRealListInitValue
(const std::string& key,
 std::vector<OC_REAL8m>& export_list)
{ // Analogous to GetGroupedStringListInitValue(), but the final
  // expanded list should consist entirely of OC_REAL8m values.  An
  // exception is thrown if key in not in init_strings, if the
  // associated value does not contain at least one element, if there is
  // a structural problem with the grouped list, of if any of the values
  // in the expanded_list cannot be completely converted to a OC_REAL8m
  // value. See notes in the GetGroupedStringListInitValue() function
  // for additional details.
  std::vector<std::string> strvals;
  FindRequiredInitValue(key,strvals);
  if(strvals.empty()) {
    std::string msg = std::string("Value for label \"");
    msg += key;
    msg += std::string("\" in Specify block is an empty list.");
    throw Oxs_ExtError(this,msg.c_str());
  }

  std::vector<std::string> expanded_list;

  // Is this a grouped list?
  if(strvals.size()<2 || strvals.back().compare(OXSEXT_EXPAND_KEY)!=0) {
    // Flat list.  If last element is OXSEXT_NOEXPAND_KEY, remove it.
    if(strvals.back().compare(OXSEXT_NOEXPAND_KEY)==0) {
      strvals.pop_back();
    }
    swap(expanded_list,strvals);
  } else {
    // Grouped list.  Replace OXSEXT_EXPAND_KEY keyword with the
    // implicit full string group count of 1.
    strvals.back() = std::string("1");
    try {
      ExpandList(strvals,expanded_list);
    } catch (Oxs_Exception& errmsg) {
      std::string msg = std::string("Error expanding group structure for label \"");
      msg += key;
      msg += std::string("\": ");
      msg += std::string(errmsg.MessageType());
      msg += std::string(":\n");
      msg += errmsg.MessageText();
      throw Oxs_ExtError(this,msg.c_str());
    }
  }

  export_list.clear();
  std::vector<std::string>::const_iterator it = expanded_list.begin();
  while(it != expanded_list.end()) {
    OC_BOOL error;
    export_list.push_back(Nb_Atof(it->c_str(),error));
    if(error) {
      std::string msg = std::string("Entry \"");
      msg += *it;
      msg += std::string("\" in value list for label \"");
      msg += key;
      msg += std::string("\" is not a REAL value.");
      throw Oxs_ExtError(this,msg.c_str());
    }
    ++it;
  }
#ifdef OC_OPEN_WATCOM_BROKEN_VECTOR_RETURNS
  export_list.size();  // Bug hack
#endif

  DeleteInitValue(key);
}

void
Oxs_Ext::GetGroupedIntListInitValue
(const std::string& key,
 std::vector<OC_INT4m>& export_list)
{ // Analogous to GetGroupedStringListInitValue(), but the final
  // expanded list should consist entirely of OC_INT4m values.  An
  // exception is thrown if key in not in init_strings, if the
  // associated value does not contain at least one element, if there is
  // a structural problem with the grouped list, of if any of the values
  // in the expanded_list cannot be completely converted to an OC_INT4m
  // value. See notes in the GetGroupedStringListInitValue() function
  // for additional details.
  std::vector<std::string> strvals;
  FindRequiredInitValue(key,strvals);
  if(strvals.empty()) {
    std::string msg = std::string("Value for label \"");
    msg += key;
    msg += std::string("\" in Specify block is an empty list.");
    throw Oxs_ExtError(this,msg.c_str());
  }

  std::vector<std::string> expanded_list;

  // Is this a grouped list?
  if(strvals.size()<2 || strvals.back().compare(OXSEXT_EXPAND_KEY)!=0) {
    // Flat list.  If last element is OXSEXT_NOEXPAND_KEY, remove it.
    if(strvals.back().compare(OXSEXT_NOEXPAND_KEY)==0) {
      strvals.pop_back();
    }
    swap(expanded_list,strvals);
  } else {
    // Grouped list.  Replace OXSEXT_EXPAND_KEY keyword with the
    // implicit full string group count of 1.
    strvals.back() = std::string("1");
    try {
      ExpandList(strvals,expanded_list);
    } catch (Oxs_Exception& errmsg) {
      std::string msg = std::string("Error expanding group structure for label \"");
      msg += key;
      msg += std::string("\": ");
      msg += std::string(errmsg.MessageType());
      msg += std::string(":\n");
      msg += errmsg.MessageText();
      throw Oxs_ExtError(this,msg.c_str());
    }
  }

  export_list.clear();
  std::vector<std::string>::const_iterator it = expanded_list.begin();
  while(it != expanded_list.end()) {
    char* endptr;
    const char* cptr=it->c_str();
    long int iresult = strtol(cptr,&endptr,10);
    if(cptr[0]=='\0' || *endptr!='\0') {
      // Error!
      std::string msg = std::string("Entry \"");
      msg += *it;
      msg += std::string("\" in value list for label \"");
      msg += key;
      msg += std::string("\" is not an INT value.");
      throw Oxs_ExtError(this,msg.c_str());
    } else {
      export_list.push_back(static_cast<OC_UINT4m>(iresult));
    }
    ++it;
  }
#ifdef OC_OPEN_WATCOM_BROKEN_VECTOR_RETURNS
  export_list.size();  // Bug hack
#endif

  DeleteInitValue(key);
}

void
Oxs_Ext::GetGroupedUIntListInitValue
(const std::string& key,
 std::vector<OC_UINT4m>& export_list)
{ // Analogous to GetGroupedStringListInitValue(), but the final
  // expanded list should consist entirely of OC_UINT4m values.  An
  // exception is thrown if key in not in init_strings, if the
  // associated value does not contain at least one element, if there is
  // a structural problem with the grouped list, of if any of the values
  // in the expanded_list cannot be completely converted to an OC_UINT4m
  // value. See notes in the GetGroupedStringListInitValue() function
  // for additional details.
  std::vector<std::string> strvals;
  FindRequiredInitValue(key,strvals);
  if(strvals.empty()) {
    std::string msg = std::string("Value for label \"");
    msg += key;
    msg += std::string("\" in Specify block is an empty list.");
    throw Oxs_ExtError(this,msg.c_str());
  }

  std::vector<std::string> expanded_list;

  // Is this a grouped list?
  if(strvals.size()<2 || strvals.back().compare(OXSEXT_EXPAND_KEY)!=0) {
    // Flat list.  If last element is OXSEXT_NOEXPAND_KEY, remove it.
    if(strvals.back().compare(OXSEXT_NOEXPAND_KEY)==0) {
      strvals.pop_back();
    }
    swap(expanded_list,strvals);
  } else {
    // Grouped list.  Replace OXSEXT_EXPAND_KEY keyword with the
    // implicit full string group count of 1.
    strvals.back() = std::string("1");
    try {
      ExpandList(strvals,expanded_list);
    } catch (Oxs_Exception& errmsg) {
      std::string msg = std::string("Error expanding group structure for label \"");
      msg += key;
      msg += std::string("\": ");
      msg += std::string(errmsg.MessageType());
      msg += std::string(":\n");
      msg += errmsg.MessageText();
      throw Oxs_ExtError(this,msg.c_str());
    }
  }

  export_list.clear();
  std::vector<std::string>::const_iterator it = expanded_list.begin();
  while(it != expanded_list.end()) {
    char* endptr;
    const char* cptr=it->c_str();
    unsigned long int uiresult = strtoul(cptr,&endptr,10);
    if(cptr[0]=='\0' || *endptr!='\0') {
      // Error!
      std::string msg = std::string("Entry \"");
      msg += *it;
      msg += std::string("\" in value list for label \"");
      msg += key;
      msg += std::string("\" is not an UINT value.");
      throw Oxs_ExtError(this,msg.c_str());
    } else {
      export_list.push_back(static_cast<OC_UINT4m>(uiresult));
    }
    ++it;
  }
#ifdef OC_OPEN_WATCOM_BROKEN_VECTOR_RETURNS
  export_list.size();  // Bug hack
#endif

  DeleteInitValue(key);
}

OC_BOOL
Oxs_Ext::DeleteInitValue(const std::string& key)
{ // Removes the specified key-value pair from init_strings.
  //  Returns 1 on success, 0 if key was not found in init_strings.
  // It seems that 'init_strings.erase(key)' should work here, but
  //  this produces a NULL-pointer de-reference under MVC++ 6.0 on
  //  Windows/Alpha.  So we just use find() and erase(it) instead.
  std::map<std::string,std::string>::iterator it = init_strings.find(key);
  if(it==init_strings.end()) return 0;
  init_strings.erase(it);
  return 1;
}

// The following static function is wrapped by member function
// Oxs_Ext::FindOrCreateObject.  The basic functionality
// is pulled into this separate routine to make it available
// outside of Oxs_Ext objects.
//   On success, fills import obj.  On error, throws a std::string
// containing an error message.
void Oxs_Ext::FindOrCreateObjectHelper
(Oxs_Director* dtr,
 const std::vector<std::string>& params,
 Oxs_OwnedPointer<Oxs_Ext>& obj,
 const char* subtype)
{
  Oxs_Ext* objptr=nullptr;
  // Check for explicit reference to existing object
  OC_UINT4m match_count=0;
  if(params.size()==1 &&
     (objptr = dtr->FindExtObject(params[0],match_count))!=nullptr) {
    obj.SetAsNonOwner(objptr);
    return;
  }
  if(match_count>1) {
      std::string msg
        = "Multiple matches found for Oxs_Ext object identifier \"";
      msg += params[0];
      msg += "\"";
      throw msg;
  }

  // Otherwise, try to create a new Oxs_Ext object
  std::string object_type;
  std::string object_initstring;
  if(params.size()==1) {
    OC_BOOL err;
    Nb_Atof(params[0].c_str(),err);
    if(subtype==nullptr || strcmp(subtype,"Oxs_ScalarField")!=0 || err) {
      // See note below about Intel C++ 5 compiler
      std::string msg = "Unable to find pre-existing Oxs_Ext object ";
      msg += params[0];
      throw msg;
    }
    // Else, implicit Oxs_UniformScalarField object creation request
    object_type = std::string("Oxs_UniformScalarField");
    object_initstring = std::string("value ");
    object_initstring += params[0];
  } else if(params.size()==2) {
    // Explicit Oxs_Ext object creation request
    object_type = params[0];
    object_initstring = params[1];
  } else if(params.size()==3 && subtype!=nullptr &&
            strcmp(subtype,"Oxs_VectorField")==0) {
    // Implicit Oxs_UniformVectorField object creation request
    object_type = std::string("Oxs_UniformVectorField");
    std::vector<std::string> tmp_sublist;
    tmp_sublist.push_back("vector");
    tmp_sublist.push_back(Nb_MergeList(params));
    object_initstring = Nb_MergeList(tmp_sublist);
  } else {
    // Note: The following construction of msg is broken up
    // into 3 separate statements, because when merged together
    // as a single statement with multiple +'s the Intel C++ 5
    // compiler deletes the string temporary associated with
    // InstanceName() too soon.
    std::string msg = std::string("Invalid parameter string detected in "
                        "Oxs_Ext reference-or-create sub-block; ");
    if(subtype!=nullptr && strcmp(subtype,"Oxs_VectorField")==0) {
      msg += std::string("Wrong number of parameters (should be 1-3)");
    } else {
      msg += std::string("Wrong number of parameters (should be 1 or 2)");
    }
    throw msg;
  }

  // If this point is reached, then a new object is requested.
  // The type is held in object_type, and the initialization
  // string is in object_initstring.
  try {
    objptr = MakeNew(object_type.c_str(),dtr,
                     object_initstring.c_str());
  } catch (Oxs_ExtError& err) {
    // See note above about Intel C++ 5 compiler
    std::string msg = "Unable to create inline Oxs_Ext object ";
    msg += params[0];
    msg += std::string(" with args ");
    msg += params[1];
    msg += std::string(" --- \n");
    msg += std::string(err);
    throw msg;
  }
  obj.SetAsOwner(objptr);
}

void
Oxs_Ext::FindOrCreateObject
(const std::vector<std::string>& params,
 Oxs_OwnedPointer<Oxs_Ext>& obj,
 const char* subtype) const
{
  try {
    FindOrCreateObjectHelper(director,params,obj,subtype);
  } catch(std::string errmsg) {
      std::string msg = "In Specify block for ";
      msg += std::string(InstanceName());
      msg += std::string(": ");
      msg += errmsg;
      throw Oxs_ExtError(this,msg.c_str());
  }
}

void
Oxs_Ext::FindOrCreateInitObject
(const std::string& label,
 const char* subtype,
 Oxs_OwnedPointer<Oxs_Ext>& obj) const
{ // This routine is intended to be used in conjuction with the
  // OXS_GET_INIT_EXT_OBJECT macro, which performs the final
  // downcast.  Error handling is taken care of here, as opposed
  // to inside the macro, because some versions of gcc (at least
  // egcs-2.91.66 on Linux/AXP) use up vast amounts of memory
  // processing the try/catch blocks.  Actually, I don't know if
  // the problem is the try/catch blocks directly, or the string
  // template shenanigans.
  try {
    std::vector<std::string> params;
    FindRequiredInitValue(label,params);
    FindOrCreateObject(params,obj,subtype);
  } catch (Oxs_ExtError& err) {
    err.Prepend(std::string("Error processing label \"")
                + label + std::string("\" --- "));
    throw;
  } catch (Oxs_Exception& err) {
    err.Prepend(std::string("Error processing label \"")
                + label + std::string("\" --- "));
    throw;
  } catch (Oc_Exception& err) {
    std::string foomsg = std::string("Error processing label \"")
                  + label + std::string("\" --- ");
    err.PrependMessage(foomsg.c_str());
    throw;
  } catch (std::exception& err) {
    std::string msg
      = std::string("System library error processing label \"")
      + label + std::string("\" --- ") + std::string(err.what());
    throw Oxs_ExtError(this,msg);
  } catch (...) {
    std::string msg = std::string("Unrecognized error processing label \"")
      + label + std::string("\".");
    throw Oxs_ExtError(this,msg);
  }
}

void Oxs_Ext::VerifyAllInitArgsUsed()
{ // Throws an exception if GetInitValueCount() != 0.  Use this in
  // combination with DeleteInitValue() to check MIF input block for
  // superfluous parameters.  This should be called in only the actual
  // instantiating class (not a parenting class).
  if(GetInitValueCount()!=0) {
    std::string msg =  std::string("Specify block includes the following"
                         " unrecognized or unused parameters:\n");
    std::map<std::string,std::string>::const_iterator it = init_strings.begin();
    while(it!=init_strings.end()) {
      std::vector<std::string> paramline;
      paramline.push_back(it->first);
      paramline.push_back(it->second);
      msg += "   " + Nb_MergeList(&paramline) + "\n";
      ++it;
    }
    throw Oxs_ExtError(this,msg.c_str());
  }
}

std::string Oxs_Ext::ExtractClassName(const std::string& name)
{
  std::string classname=name;
  std::string::size_type endpt=classname.find(':');
  if(endpt!=std::string::npos) {
    classname.resize(endpt); // colon found; truncate
  }
  return classname;
}

std::string Oxs_Ext::ExtractInstanceTail(const std::string& name)
{
  std::string::size_type index = name.find(':');
  std::string tail; // Default instance tail is empty string
  if(index!=std::string::npos) {
    tail = name.c_str()+index+1; // Copy tail
  }
  return tail;
}

OC_BOOL Oxs_Ext::ValidateIdStrings() const
{
  std::string classrequest=ExtractClassName(instanceId);
  if(classrequest.compare(ClassName())!=0) {
    // Error, wrong type!
    std::string msg = std::string("Incorrect object type request (");
    msg += classrequest;
    msg += std::string(") in ");
    msg += std::string(ClassName());
    msg += std::string(" constructor.");
    throw Oxs_ExtError(this,msg.c_str());
  }
  return 1;
}


// Oxs_Ext Registration code /////////////////////////////////////

Oxs_ExtRegistrationBlock::Oxs_ExtRegistrationBlock
(const char* name,Oxs_ExtChildConstructFunc* ctr)
  : classid(name), construct(ctr)
{
  Oxs_Ext::Register(*this);
}

// Function that returns a reference to an STL "map" of all registered
// classes.  The map is a static variable of RegClasses(). This insures
// the map is initialized before it is used, which would otherwise be
// difficult, because Oxs_Ext child classes call Oxs_Ext::Register
// during static initialization.  (See Section 9.4.1 of "The C++
// Programming Language," Bjarne Stroustrup, 3rd edition for a
// discussion of nonlocal variable initialization order.)
std::map<std::string,Oxs_ExtRegistrationBlock>& Oxs_Ext::RegClasses()
{
  static std::map<std::string,Oxs_ExtRegistrationBlock> regclasses;
  return regclasses;
}

void Oxs_Ext::Register(Oxs_ExtRegistrationBlock const& regblk)
{
  std::map<std::string,Oxs_ExtRegistrationBlock>& regclasses=RegClasses();
  regclasses[regblk.classid]=regblk;
}

Oxs_Ext* Oxs_Ext::MakeNew
(const char* idstring, // Child object name
 Oxs_Director* dtr,    // App director
 const char* argstr)   // MIF input block params
{
  std::map<std::string,Oxs_ExtRegistrationBlock>& regclasses=RegClasses();
  std::string classname(ExtractClassName(idstring));
  std::map<std::string,Oxs_ExtRegistrationBlock>::iterator it =
    regclasses.find(classname);
  if(it==regclasses.end()) {
    std::string msg = std::string("In Oxs_Ext::MakeNew();"
                        " unrecognized object class: ");
    msg += classname;
    throw Oxs_ExtErrorUnregisteredType(msg.c_str());
  }
  Oxs_Ext* obj=nullptr;
  try {
    obj=it->second.construct(idstring,dtr,argstr);
    obj->ValidateIdStrings();  // Verify we got the right one! (Safety)
  }
  catch (Oxs_ExtError& err) {
    throw Oxs_ExtErrorConstructFailure(err.c_str());
  }
  return obj;
}

std::string Oxs_Ext::ListRegisteredChildClasses()
{
  std::map<std::string,Oxs_ExtRegistrationBlock>& regclasses=RegClasses();
  std::string result("Oxs Registration List ---");
  std::map<std::string,Oxs_ExtRegistrationBlock>::iterator it;
  for(it=regclasses.begin();it!=regclasses.end();++it) {
    result.append("\n ");
    result.append(it->first);
  }
  return result;
}


void
Oxs_Ext::StageRequestCount(unsigned int& min,unsigned int& max) const
{
  min=0;  max=UINT_MAX; // No restriction.
}

void
Oxs_Ext::Fill__user_outputs_init
(const Oxs_SimState& state,int number_of_threads)
{ // NOTE 1: This code assumes that the cells in the mesh
  //         are uniformly sized.
  // NOTE 2: This code assumes that Ms is fixed.
#ifndef NDEBUG
  if(!state.mesh->HasUniformCellVolumes()) {
    throw Oxs_ExtError(this,"NEW CODE REQUIRED: Current"
                         " user outputs require meshes "
                         " with uniform cell sizes, such as "
                         "Oxs_RectangularMesh.");
  }
#endif

  const OC_INDEX size = state.mesh->Size();
  for(OC_INDEX index=0;index<user_output.GetSize();++index) {
    OxsExtUserOutput& uo = user_output[index];
    Oxs_ChunkScalarOutput<Oxs_Ext>& output = uo.output;
    if(output.cache.state_id == state.Id()) {
      continue;  // Already done
    }
    output.cache.state_id = 0;

    if(uo.source_field==nullptr) {
      // Source field lookup hasn't been performed yet;
      // Do it now.
      uo.LookupSource(InstanceName());
    }

    if(uo.source_field_scalar) {
      uo.source_field_scalar->UpdateCache(&state);
    } else if(uo.source_field_threevector) {
      uo.source_field_threevector->UpdateCache(&state);
    }

    // Initialize selector and selector scaling
    if(uo.source_field_scalar
       && !uo.selector_scalar.CheckMesh(state.mesh)) {
      // Initialize source scalar field.  When chunk vector fields
      // are coded, call their initializer instead.
      Oxs_OwnedPointer<Oxs_ScalarField> tmpinit; // Initializer
      OXS_GET_EXT_OBJECT(uo.selector_init,
                         Oxs_ScalarField,tmpinit);
      tmpinit->FillMeshValue(state.mesh,uo.selector_scalar);

      OC_INDEX cell_count = size;
      if(uo.exclude_0_Ms) {
        const Oxs_MeshValue<OC_REAL8m>& Ms = *(state.Ms);
        cell_count = 0;
        for(OC_INDEX j=0;j<size;++j) {
          if(0.0==Ms[j]) {
            uo.selector_scalar[j] = 0.0;
          } else {
            ++cell_count;
          }
        }
      }

      uo.scaling = 1.0; // safety
      if(uo.normalize) {
        OC_REAL8m sum=0.0;
        for(OC_INDEX j=0;j<size;++j) {
          sum += abs(uo.selector_scalar[j]);
        }
        if(sum>0.0) uo.scaling = 1.0/sum;
      } else {
        if(size>0.0) uo.scaling = 1.0/static_cast<OC_REAL8m>(cell_count);
      }
      uo.scaling *= uo.user_scaling;
    } else if(uo.source_field_threevector
              && !uo.selector_threevector.CheckMesh(state.mesh)) {
      // Initialize source threevector field.  When chunk vector fields
      // are coded, call their initializer instead.
      Oxs_OwnedPointer<Oxs_VectorField> tmpinit; // Initializer
      OXS_GET_EXT_OBJECT(uo.selector_init,
                         Oxs_VectorField,tmpinit);
      tmpinit->FillMeshValue(state.mesh,uo.selector_threevector);

      OC_INDEX cell_count = size;
      if(uo.exclude_0_Ms) {
        const Oxs_MeshValue<OC_REAL8m>& Ms = *(state.Ms);
        cell_count = 0;
        for(OC_INDEX j=0;j<size;++j) {
          if(0.0==Ms[j]) {
            uo.selector_threevector[j].Set(0,0,0);
          } else {
            ++cell_count;
          }
        }
      }

      uo.scaling = 1.0; // safety
      if(uo.normalize) {
        OC_REAL8m sum=0.0;
        for(OC_INDEX j=0;j<size;++j) {
          sum += sqrt(uo.selector_threevector[j].MagSq());
        }
        if(sum>0.0) uo.scaling = 1.0/sum;
      } else {
        if(size>0.0) uo.scaling = 1.0/static_cast<OC_REAL8m>(cell_count);
      }
      uo.scaling *= uo.user_scaling;
    }

    // Set up thread results vector for each output.
    std::vector<OC_REAL8m>& chunk = uo.chunk_storage;
    chunk.resize(number_of_threads);
    for(int i=0;i<number_of_threads;++i) {
      chunk[i] = 0.0;
    }

  } // index<user_output.GetSize()
}

void
Oxs_Ext::Fill__user_outputs
(const Oxs_SimState& state,
 OC_INDEX node_start,
 OC_INDEX node_stop,
 int threadnumber)
{ // NOTE 1: This code assumes that the cells in the mesh
  //         are uniformly sized.
  // NOTE 2: This code assumes that Ms is fixed.
  for(OC_INDEX index=0;index<user_output.GetSize();++index) {
    OxsExtUserOutput& uo = user_output[index];
    Oxs_ChunkScalarOutput<Oxs_Ext>& output = uo.output;
    if(output.cache.state_id != 0) {
      continue;
    }
    if(uo.source_field_scalar != nullptr) {
      // Scalar fields
      const Oxs_MeshValue<OC_REAL8m>* sourceptr
        = uo.source_field_scalar->GetCacheBuffer(&state);
      if(sourceptr == nullptr) {
        throw Oxs_ExtError(this,"Programming error;"
                           " source field cache buffer not available.");
      }
      const Oxs_MeshValue<OC_REAL8m>& source = *sourceptr;
      const Oxs_MeshValue<OC_REAL8m>& selector = uo.selector_scalar;

      OC_REAL8m sum=0.0;
      for(OC_INDEX i=node_start;i<node_stop;++i) {
        sum += (source[i]*selector[i]);
      }
      uo.chunk_storage[threadnumber] += sum;
    } else {
      // Threevector fields
      const Oxs_MeshValue<ThreeVector>* sourceptr
        = uo.source_field_threevector->GetCacheBuffer(&state);
      if(sourceptr == nullptr) {
        throw Oxs_ExtError(this,"Programming error;"
                           " source field cache buffer not available.");
      }
      const Oxs_MeshValue<ThreeVector>& source = *sourceptr;
      const Oxs_MeshValue<ThreeVector>& selector = uo.selector_threevector;

      OC_REAL8m sum=0.0;
      for(OC_INDEX i=node_start;i<node_stop;++i) {
        sum += (source[i]*selector[i]);
      }
      uo.chunk_storage[threadnumber] += sum;
    }
  } // index<user_output.GetSize()
}

void
Oxs_Ext::Fill__user_outputs_fini
(const Oxs_SimState& state,int number_of_threads)
{
  for(OC_INDEX index=0;index<user_output.GetSize();++index) {
    OxsExtUserOutput& uo = user_output[index];
    Oxs_ChunkScalarOutput<Oxs_Ext>& output = uo.output;
    if(output.cache.state_id != 0) {
      continue;
    }
    std::vector<OC_REAL8m>& chunk = uo.chunk_storage;
    OC_REAL8m sum = chunk[0];
    for(int i=1;i<number_of_threads;++i) {
      sum += chunk[i];
    }
    output.cache.value=sum*uo.scaling;
    output.cache.state_id=state.Id();
  } // index<user_output.GetSize()
}

void
Oxs_Ext::Fill__user_outputs_shares
(std::vector<Oxs_BaseChunkScalarOutput*>& buddy_list)
{
  buddy_list.clear();
  for(OC_INDEX index=0;index<user_output.GetSize();++index) {
    OxsExtUserOutput& uo = user_output[index];
    buddy_list.push_back(&(uo.output));
  }
}
