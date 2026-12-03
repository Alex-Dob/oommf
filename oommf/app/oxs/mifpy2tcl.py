# File: mifpy2tcl.py
# Purpose: Converts a MIF/Python 1.0 (aka PyMIF) file to Mif/Tcl 2.2

# TODO: Some way to carry over some comments from MIF/Py to MIF/Tcl?!
# Maybe pre-process file string to replace say '###' strings into a
# COMMENT command that then copies the text following ### into a
# #+string Tcl comment?

mifpy2tcl_version = '1.0'
miftcl_target = '2.2'

import argparse
import re
import sys

# Parse command line arguments.
parser = argparse.ArgumentParser(
    prog='mifpy2tcl',
    description=f'Converts a MIF/Python\
                  {mifpy2tcl_version} file to Mif/Tcl {miftcl_target}')
parser.add_argument('-infile', type=argparse.FileType('r'),
                    default=sys.stdin,
                    help='Input MIF/Python file; default is stdin')
parser.add_argument('-outfile', type=argparse.FileType('w'),
                    default=sys.stdout,
                    help='Output MIF/Tcl file; default is stdout')
parser.add_argument('-p','-parameters','--parameters', nargs='+',
                    help='Optional named parameters')
parser.add_argument('-alt',default=False, action='store_true',
                    help='Alternative parameter handling')
parser.add_argument('--version', action='version', version='%(prog)s ' + mifpy2tcl_version)

args = parser.parse_args()

# Store Mif parameters
if args.parameters:
    if len(args.parameters) % 2 != 0:
        print('ERROR: --parameters count must be even, not '
              + str(len(args.parameters)),file=sys.stderr)
        sys.exit(8)
    mifparams = {args.parameters[i] : args.parameters[i+1]
                 for i in range(0, len(args.parameters), 2)}
else:
    mifparams = {}

# Read PyMIF input file
pymif = args.infile.read()
args.infile.close()

headcheck = re.search('^#[ \t]*mif/python[ \t]*([0-9]+)[.]([0-9]+)',pymif,re.IGNORECASE)
if not headcheck or int(headcheck.group(1)) != 1:
    print('ERROR: Input file missing "# MIF/Python" header',file=sys.stderr)
    sys.exit(9)

# Mif/Python -> Mif/Tcl conversion routines
make_string_depth=0
def MakeString(val):
    global make_string_depth
    if type(val) == str:
        result=val
        if len(result.split()) != 1:
            result='{'+result+'}'
    elif type(val) == int or type(val) == float:
        result=str(val)
    elif type(val) == dict and len(val) == 0:
        result='{}'
    elif type(val) == dict:
        valcopy = val.copy()
        result = ''
        closestr = '}'
        if 'class' in valcopy:
            extobj = MakeString(valcopy.pop('class'))
            if 'instance' in valcopy:
                extobj += ':' + MakeString(valcopy.pop('instance'))
            result = '{ ' + extobj + ' '
            closestr += '}'
        result += '{\n'
        make_string_depth += 1
        for i, j in valcopy.items():
            i = re.sub('^comment.*','comment',MakeString(i))
            # The re.sub provides multiple comment support
            j = MakeString(j)
            result +=  ' '*make_string_depth + i + ' ' + j + '\n'
        make_string_depth -= 1
        result += ' '*make_string_depth + closestr
    elif hasattr(val,'__iter__'): # lists, tuples, sets
        work = []
        for i in val:
            work.append(MakeString(i))
        result='{' + ' '.join(work) + '}'
    else: # Fall back
        result=str(val)
        if len(result.split()) > 1:
            result='{'+result+'}'
    return(result)


simple_commands = ('SetOptions', 'ClearSpec', 'DateSort', 'Report', 'RandomSeed')
for cmd in simple_commands:
    cmdstr='''\
def {cmdname}(*args):
    global tclmif
    tclmif += '\\n{cmdname}'
    for a in args:
        tclmif += ' ' + MakeString(a)
    tclmif.rstrip()
'''.format(cmdname=cmd)
    exec(cmdstr)

# def SetOptions(optblock):
#     global tclmif
#     tclmif += '\nSetOptions ' + MakeString(optblock)

# def RandomSeed(iseed):
#     global tclmif
#     tclmif += '\nRandomSeed '+ str(iseed)


def Specify(specblock):
    global tclmif, args
    speccopy = specblock.copy()
    classname = MakeString(speccopy.pop('class'))
    if 'instance' in speccopy:
        classname += ":" + MakeString(speccopy.pop('instance'))
    if not args.alt or not [val for val in speccopy.values() if '$' in str(val)]:
        tclmif += '\nSpecify ' + classname + ' ' + MakeString(speccopy)
    else:
        # In 'Create MIF/Tcl and hold' (i.e., -alt) mode, if '$' appears
        # in speccopy then wrap parameter block in a Tcl subst.
        tclmif += '\nSpecify ' + classname + ' [subst ' + MakeString(speccopy) + ']\n'


def TclCode(codestr):
    global tclmif
    tclmif += '\n'+codestr.strip()


def Parameter(varname,defval=None):
    global tclmif, mifparams, mifparams_used
    pname = MakeString(varname)
    if pname in mifparams.keys():
        # Substitute parameter
        baseval = mifparams[pname]
        pval = MakeString(baseval)
        record='set ' + pname + ' ' + pval
        mifparams_used.add(pname)
    else:
        # Carry parameter over to MIF/Tcl
        record='Parameter ' + MakeString(varname)
        baseval = defval
        if defval == None:
            if not args.alt:
                print(f'ERROR: Missing value for required parameter {pname}',
                      file=sys.stderr)
                sys.exit(5)
        else:
            if not args.alt:  # Immediate processing
                pval = MakeString(baseval)
                record += ' ' + pval
            else:  # Create MIF/Tcl and hold for additional editing
                pval = '$' + MakeString(pname)
                record += ' ' + MakeString(baseval)
    if 'pval' in locals():
        # Add pname to the Python global namespace for future use
        # inside Python interpreter. This is messy; it may be better
        # to make this script a class or module in which case we
        # could do something like
        #   setattr(self,pname,mifparams[pname])
        liftstr='global ' + pname + '\n' + pname + ' = '
        try:
            exec(liftstr + str(baseval))
        except:
            exec(liftstr + '"' + str(baseval) + '"')
    tclmif += '\n' + record.strip()

def Destination(desttag,appname,new=0,basename=None):
    global tclmif
    record='\nDestination ' + MakeString(desttag) + ' ' + MakeString(appname)
    if new != 0:
        record += ' new'
    if basename is not None:
        record += ' -basename ' + MakeString(basename)
    tclmif += record

def Schedule(outname,desttag,event,frequency=None,filter=None):
    global tclmif
    request = [MakeString(outname),MakeString(desttag),event]
    if frequency is not None:
        request.append(MakeString(frequency))
    elif filter is not None:
        request.append('{}')
    if filter is not None:
        request.append(MakeString(filter))
    record = ' '.join(request)
    tclmif += '\nSchedule ' + record.strip()

# Process input file
tclmif=''
mifparams_used = set()
exec(pymif)

mifparams_unused = {k for k in mifparams if k not in mifparams_used}
if mifparams_unused:
    print(f'ERROR: Unused command line parameters: {mifparams_unused}',
          file=sys.stderr)
    sys.exit(2)

# Hmm, should we have version switch or autodetect based
# on basename and/or SetOptions?
print('# MIF 2.2', file = args.outfile)
print('# Output produced by ' + parser.prog + ', version ' + mifpy2tcl_version,
      file = args.outfile)
if mifparams_used:
    print('#  Processed parameters: ' + str(mifparams_used).strip('{}') + '\n',
          file = args.outfile)
print(tclmif.strip(), file = args.outfile)
args.outfile.close()
sys.exit(0)
