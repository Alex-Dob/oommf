# LaTeX2HTML 2021.2 (Released July 1, 2021)
# Associate sections original text with physical files.


$key = q/1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '0%:%'."$dir".q|userguide.html%:%OOMMF User's Guide%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}userguide.html"} = 1;

$key = q/1 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Disclaimer.html%:%Disclaimer%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Disclaimer.html"} = 1;

$key = q/1 0 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Micromagnetic_Problem_File_.html%:%Micromagnetic Problem File Source: FileSource%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Micromagnetic_Problem_File_.html"} = 1;

$key = q/1 0 11 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|2D_Micromagnetic_Solver.html%:%The 2D Micromagnetic Solver%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver.html"} = 1;

$key = q/1 0 11 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|2D_Micromagnetic_Interactiv.html%:%The 2D Micromagnetic Interactive Solver: mmSolve2D%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Interactiv.html"} = 1;

$key = q/1 0 11 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OOMMF_2D_Micromagnetic_Solv.html%:%OOMMF 2D Micromagnetic Solver Batch System%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_2D_Micromagnetic_Solv.html"} = 1;

$key = q/1 0 11 2 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|2D_Micromagnetic_Solver_Bat.html%:%2D Micromagnetic Solver Batch Interface: batchsolve%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver_Bat.html"} = 1;

$key = q/1 0 11 2 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|2D_Micromagnetic_Solver_Bat2.html%:%2D Micromagnetic Solver Batch Scheduling System%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver_Bat2.html"} = 1;

$key = q/1 0 11 2 2 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|2D_Micromagnetic_Solver_Bat2.html%:%Master Scheduling Control: batchmaster%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver_Bat2.html"} = 1;

$key = q/1 0 11 2 2 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|2D_Micromagnetic_Solver_Bat2.html%:%Task Control: batchslave%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver_Bat2.html"} = 1;

$key = q/1 0 11 2 2 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|2D_Micromagnetic_Solver_Bat2.html%:%Batch Task Scripts%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver_Bat2.html"} = 1;

$key = q/1 0 11 2 2 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|2D_Micromagnetic_Solver_Bat2.html%:%Sample task scripts%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}2D_Micromagnetic_Solver_Bat2.html"} = 1;

$key = q/1 0 12 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Data_Table_Display_mmDataTa.html%:%Data Table Display: mmDataTable%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Data_Table_Display_mmDataTa.html"} = 1;

$key = q/1 0 13 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Data_Graph_Display_mmGraph.html%:%Data Graph Display: mmGraph%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Data_Graph_Display_mmGraph.html"} = 1;

$key = q/1 0 14 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Vector_Field_Display_mmDisp.html%:%Vector Field Display: mmDisp%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Vector_Field_Display_mmDisp.html"} = 1;

$key = q/1 0 15 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Data_Archive_mmArchive.html%:%Data Archive: mmArchive%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Data_Archive_mmArchive.html"} = 1;

$key = q/1 0 16 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Documentation_Viewer_mmHelp.html%:%Documentation Viewer: mmHelp%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Documentation_Viewer_mmHelp.html"} = 1;

$key = q/1 0 17 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Command_Line_Utilities.html%:%Command Line Utilities%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Command_Line_Utilities.html"} = 1;

$key = q/1 0 17 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Bitmap_File_Format_Conversi.html%:%Bitmap File Format Conversion:
          any2ppm%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Bitmap_File_Format_Conversi.html"} = 1;

$key = q/1 0 17 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Killing_OOMMF_Processes_kil.html%:%Killing OOMMF Processes: killoommf%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Killing_OOMMF_Processes_kil.html"} = 1;

$key = q/1 0 17 11 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Last_Oxsii_Boxsi_Run_lastjo.html%:%Last Oxsii/Boxsi Run:
            lastjob%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Last_Oxsii_Boxsi_Run_lastjo.html"} = 1;

$key = q/1 0 17 12 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OOMMF_Host_Server_launchhos.html%:%The OOMMF Host Server:
   launchhost%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_Host_Server_launchhos.html"} = 1;

$key = q/1 0 17 13 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Oxs_Log_File_Review_logrevi.html%:%Oxs Log File Review: logreview%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Oxs_Log_File_Review_logrevi.html"} = 1;

$key = q/1 0 17 14 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|H_Fields_from_Magnetization.html%:%<SPAN  CLASS="textbf">H</SPAN> Fields from Magnetization (2D):
            mag2hfield%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}H_Fields_from_Magnetization.html"} = 1;

$key = q/1 0 17 15 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|mifconvert.html%:%MIF Format Conversion: mifconvert%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}mifconvert.html"} = 1;

$key = q/1 0 17 16 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|PyMIF_to_MIF_Tcl_Format_Con.html%:%PyMIF to MIF/Tcl Format Conversion: mifpy2tcl%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}PyMIF_to_MIF_Tcl_Format_Con.html"} = 1;

$key = q/1 0 17 17 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Process_Nicknames_nickname.html%:%Process Nicknames: nickname%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Process_Nicknames_nickname.html"} = 1;

$key = q/1 0 17 18 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|ODT_Derived_Quantity_Calcul.html%:%ODT Derived Quantity Calculator: odtcalc%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}ODT_Derived_Quantity_Calcul.html"} = 1;

$key = q/1 0 17 19 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|ODT_Table_Concatenation_odt.html%:%ODT Table Concatenation: odtcat%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}ODT_Table_Concatenation_odt.html"} = 1;

$key = q/1 0 17 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Making_Data_Tables_from_Vec.html%:%Making Data Tables from Vector Fields:
          avf2odt%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Making_Data_Tables_from_Vec.html"} = 1;

$key = q/1 0 17 20 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|ODT_Column_Extraction_odtco.html%:%ODT Column Extraction: odtcols%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}ODT_Column_Extraction_odtco.html"} = 1;

$key = q/1 0 17 21 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Oxs_Package_Management_oxsp.html%:%Oxs Package Management:
            oxspkg%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Oxs_Package_Management_oxsp.html"} = 1;

$key = q/1 0 17 22 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Oxs_Regression_Tests_oxsreg.html%:%Oxs Regression Tests:
            oxsregression%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Oxs_Regression_Tests_oxsreg.html"} = 1;

$key = q/1 0 17 23 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OOMMF_Process_ID_Informatio.html%:%OOMMF and Process ID Information: pidinfo%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_Process_ID_Informatio.html"} = 1;

$key = q/1 0 17 24 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Platform_Independent_Make_p.html%:%Platform-Independent Make:
            pimake%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Platform_Independent_Make_p.html"} = 1;

$key = q/1 0 17 25 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Suspending_Oxs_Processes_su.html%:%Suspending Oxs Processes: suspend%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Suspending_Oxs_Processes_su.html"} = 1;

$key = q/1 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Vector_Field_File_Format_Co.html%:%Vector Field File Format Conversion:
          avf2ovf%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Vector_Field_File_Format_Co.html"} = 1;

$key = q/1 0 17 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Making_Bitmaps_from_Vector_.html%:%Making Bitmaps from Vector Fields:
            avf2ppm%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Making_Bitmaps_from_Vector_.html"} = 1;

$key = q/1 0 17 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Making_PostScript_Scalable_.html%:%Making PostScript and Scalable Vector Graphics from Vector Fields:
            avf2ps%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Making_PostScript_Scalable_.html"} = 1;

$key = q/1 0 17 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Making_Scalable_Vector_Grap.html%:%Making Scalable Vector Graphics from Vector Fields:
            avf2svg%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Making_Scalable_Vector_Grap.html"} = 1;

$key = q/1 0 17 7 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Vector_Field_File_Differenc.html%:%Vector Field File Difference:
          avfdiff%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Vector_Field_File_Differenc.html"} = 1;

$key = q/1 0 17 8 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Field_from_Magnetization_3D.html%:%Field from Magnetization (3D):
            computefield%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Field_from_Magnetization_3D.html"} = 1;

$key = q/1 0 17 9 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Cyclic_Redundancy_Check_crc.html%:%Cyclic Redundancy Check: crc32%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Cyclic_Redundancy_Check_crc.html"} = 1;

$key = q/1 0 18 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Problem_Specification_File_.html%:%Problem Specification File Formats (MIF)%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Problem_Specification_File_.html"} = 1;

$key = q/1 0 18 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|MIF_1_1.html%:%MIF 1.1%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_1_1.html"} = 1;

$key = q/1 0 18 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Material_parameters.html%:%Material parameters%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Material_parameters.html"} = 1;

$key = q/1 0 18 1 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Demag_specification.html%:%Demag specification%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Demag_specification.html"} = 1;

$key = q/1 0 18 1 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Part_geometry.html%:%Part geometry%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Part_geometry.html"} = 1;

$key = q/1 0 18 1 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Initial_magnetization.html%:%Initial magnetization%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Initial_magnetization.html"} = 1;

$key = q/1 0 18 1 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Experiment_parameters.html%:%Experiment parameters%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Experiment_parameters.html"} = 1;

$key = q/1 0 18 1 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Output_specification.html%:%Output specification%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Output_specification.html"} = 1;

$key = q/1 0 18 1 7 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Miscellaneous.html%:%Miscellaneous%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Miscellaneous.html"} = 1;

$key = q/1 0 18 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|MIF_1_2.html%:%MIF 1.2%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_1_2.html"} = 1;

$key = q/1 0 18 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|MIF_2_1.html%:%MIF 2.1%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_2_1.html"} = 1;

$key = q/1 0 18 3 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|MIF_2_1_File_Overview.html%:%MIF 2.1 File Overview%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_2_1_File_Overview.html"} = 1;

$key = q/1 0 18 3 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|MIF_2_1_Extension_Commands.html%:%MIF~2.1 Extension Commands%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_2_1_Extension_Commands.html"} = 1;

$key = q/1 0 18 3 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Specify_Conventions.html%:%Specify Conventions%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Specify_Conventions.html"} = 1;

$key = q/1 0 18 3 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Variable_Substitution.html%:%Variable Substitution%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Variable_Substitution.html"} = 1;

$key = q/1 0 18 3 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Sample_MIF_2_1_File.html%:%Sample MIF~2.1 File%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Sample_MIF_2_1_File.html"} = 1;

$key = q/1 0 18 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|MIF_2_2.html%:%MIF 2.2%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_2_2.html"} = 1;

$key = q/1 0 18 4 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Differences_between_MIF_2_2.html%:%Differences between MIF~2.2 and MIF~2.1 Formats%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Differences_between_MIF_2_2.html"} = 1;

$key = q/1 0 18 4 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|MIF_2_2_New_Extension_Comma.html%:%MIF~2.2 New Extension Commands%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_2_2_New_Extension_Comma.html"} = 1;

$key = q/1 0 18 4 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Sample_MIF_2_2_File.html%:%Sample MIF~2.2 File%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Sample_MIF_2_2_File.html"} = 1;

$key = q/1 0 18 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Tips_for_writing_MIF_2_x_fi.html%:%Tips for writing MIF 2.x files%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Tips_for_writing_MIF_2_x_fi.html"} = 1;

$key = q/1 0 18 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|PyMIF_1_0.html%:%PyMIF 1.0%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}PyMIF_1_0.html"} = 1;

$key = q/1 0 18 6 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Introduction_to_PyMIF_1_0.html%:%Introduction to PyMIF 1.0%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Introduction_to_PyMIF_1_0.html"} = 1;

$key = q/1 0 18 6 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Sample_PyMIF_1_0_File.html%:%Sample PyMIF~1.0 File%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Sample_PyMIF_1_0_File.html"} = 1;

$key = q/1 0 19 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Data_Table_File_Format_ODT.html%:%Data Table File Format (ODT)%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Data_Table_File_Format_ODT.html"} = 1;

$key = q/1 0 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Overview_OOMMF.html%:%Overview of OOMMF%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Overview_OOMMF.html"} = 1;

$key = q/1 0 20 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Vector_Field_File_Format_OV.html%:%Vector Field File Format (OVF)%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Vector_Field_File_Format_OV.html"} = 1;

$key = q/1 0 20 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OVF_0_0_format.html%:%The OVF 0.0 format%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OVF_0_0_format.html"} = 1;

$key = q/1 0 20 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OVF_1_0_format.html%:%The OVF 1.0 format%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OVF_1_0_format.html"} = 1;

$key = q/1 0 20 2 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Segment_Header_block.html%:%Segment Header block%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Segment_Header_block.html"} = 1;

$key = q/1 0 20 2 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Data_block.html%:%Data block%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Data_block.html"} = 1;

$key = q/1 0 20 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OVF_2_0_format.html%:%The OVF 2.0 format%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OVF_2_0_format.html"} = 1;

$key = q/1 0 21 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Integer_Field_File_Format_O.html%:%Integer Field File Format (OIF)%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Integer_Field_File_Format_O.html"} = 1;

$key = q/1 0 22 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Troubleshooting.html%:%Troubleshooting%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Troubleshooting.html"} = 1;

$key = q/1 0 23 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Credits.html%:%Credits%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Credits.html"} = 1;

$key = q/1 0 24 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|bibliography.html%:%Bibliography%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}bibliography.html"} = 1;

$key = q/1 0 25 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|docindex.html%:%Index%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}docindex.html"} = 1;

$key = q/1 0 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Installation.html%:%Installation%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Installation.html"} = 1;

$key = q/1 0 3 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Requirements.html%:%Requirements%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Requirements.html"} = 1;

$key = q/1 0 3 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Basic_Installation.html%:%Basic Installation%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Basic_Installation.html"} = 1;

$key = q/1 0 3 2 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Download.html%:%Download%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Download.html"} = 1;

$key = q/1 0 3 2 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Effects_Installed_Tcl_Tk.html%:%Effects of the Installed Tcl/Tk%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Effects_Installed_Tcl_Tk.html"} = 1;

$key = q/1 0 3 2 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Check_Your_Platform_Configu.html%:%Check Your Platform Configuration%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Check_Your_Platform_Configu.html"} = 1;

$key = q/1 0 3 2 3 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Check_Your_Platform_Configu.html%:%Additional Configuration Issues on Windows%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Check_Your_Platform_Configu.html"} = 1;

$key = q/1 0 3 2 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Compiling_Linking.html%:%Compiling and Linking%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Compiling_Linking.html"} = 1;

$key = q/1 0 3 2 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Installing.html%:%Installing%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Installing.html"} = 1;

$key = q/1 0 3 2 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Using_OOMMF_Software.html%:%Using OOMMF Software%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Using_OOMMF_Software.html"} = 1;

$key = q/1 0 3 2 7 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Reporting_Problems.html%:%Reporting Problems%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Reporting_Problems.html"} = 1;

$key = q/1 0 3 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Advanced_Installation.html%:%Advanced Installation%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Advanced_Installation.html"} = 1;

$key = q/1 0 3 3 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Reducing_Disk_Space_Usage.html%:%Reducing Disk Space Usage%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Reducing_Disk_Space_Usage.html"} = 1;

$key = q/1 0 3 3 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Local_Customizations.html%:%Local Customizations%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Local_Customizations.html"} = 1;

$key = q/1 0 3 3 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Optimization.html%:%Optimization%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Optimization.html"} = 1;

$key = q/1 0 3 3 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Parallelization.html%:%Parallelization%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Parallelization.html"} = 1;

$key = q/1 0 3 3 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Managing_OOMMF_Platform_Nam.html%:%Managing OOMMF Platform Names%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Managing_OOMMF_Platform_Nam.html"} = 1;

$key = q/1 0 3 3 5 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Managing_OOMMF_Platform_Nam.html%:%Changing the name OOMMF assigns to your platform%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Managing_OOMMF_Platform_Nam.html"} = 1;

$key = q/1 0 3 3 5 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Managing_OOMMF_Platform_Nam.html%:%Adding a new platform type%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Managing_OOMMF_Platform_Nam.html"} = 1;

$key = q/1 0 3 3 5 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Managing_OOMMF_Platform_Nam.html%:%Resolving platform name conflicts%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Managing_OOMMF_Platform_Nam.html"} = 1;

$key = q/1 0 3 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Platform_Specific_Installat.html%:%Platform Specific Installation Issues%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Platform_Specific_Installat.html"} = 1;

$key = q/1 0 3 4 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Unix_Configuration.html%:%Unix Configuration%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Unix_Configuration.html"} = 1;

$key = q/1 0 3 4 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Unix_Configuration.html%:%Missing Tcl/Tk files%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Unix_Configuration.html"} = 1;

$key = q/1 0 3 4 1 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Unix_Configuration.html%:%Compiler Optimization Options%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Unix_Configuration.html"} = 1;

$key = q/1 0 3 4 1 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Unix_Configuration.html%:%Portland Group pgCC compiler on Linux%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Unix_Configuration.html"} = 1;

$key = q/1 0 3 4 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|macOS_Configuration.html%:%macOS Configuration%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}macOS_Configuration.html"} = 1;

$key = q/1 0 3 4 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Microsoft_Windows_Options.html%:%Microsoft Windows Options%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Microsoft_Windows_Options.html"} = 1;

$key = q/1 0 3 4 3 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Microsoft_Windows_Options.html%:%Using Microsoft Visual C++%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Microsoft_Windows_Options.html"} = 1;

$key = q/1 0 3 4 3 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Microsoft_Windows_Options.html%:%Using MinGW g++%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Microsoft_Windows_Options.html"} = 1;

$key = q/1 0 3 4 3 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Microsoft_Windows_Options.html%:%Using the Cygwin toolkit%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Microsoft_Windows_Options.html"} = 1;

$key = q/1 0 3 4 3 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '5%:%'."$dir".q|Microsoft_Windows_Options.html%:%Setting the TCL_LIBRARY environment variable%:%| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Microsoft_Windows_Options.html"} = 1;

$key = q/1 0 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|quickstart.html%:%Quick Start: Example OOMMF Session%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}quickstart.html"} = 1;

$key = q/1 0 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|OOMMF_Architecture_Overview.html%:%OOMMF Architecture Overview%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_Architecture_Overview.html"} = 1;

$key = q/1 0 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Command_Line_Launching.html%:%Command Line Launching%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Command_Line_Launching.html"} = 1;

$key = q/1 0 7 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|OOMMF_Launcher_Control_Inte.html%:%OOMMF Launcher/Control Interface: mmLaunch%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_Launcher_Control_Inte.html"} = 1;

$key = q/1 0 8 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|OOMMF_eXtensible_Solver.html%:%OOMMF eXtensible Solver%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_eXtensible_Solver.html"} = 1;

$key = q/1 0 8 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OOMMF_eXtensible_Solver_Int.html%:%OOMMF eXtensible Solver Interactive Interface:
Oxsii%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_eXtensible_Solver_Int.html"} = 1;

$key = q/1 0 8 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|OOMMF_eXtensible_Solver_Bat.html%:%OOMMF eXtensible Solver Batch Interface: Boxsi%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}OOMMF_eXtensible_Solver_Bat.html"} = 1;

$key = q/1 0 8 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Standard_Oxs_Ext_Child_Clas.html%:%Standard Oxs_Ext Child Classes%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Standard_Oxs_Ext_Child_Clas.html"} = 1;

$key = q/1 0 8 3 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Atlases.html%:%Atlases%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Atlases.html"} = 1;

$key = q/1 0 8 3 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Meshes.html%:%Meshes%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Meshes.html"} = 1;

$key = q/1 0 8 3 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Energies.html%:%Energies%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Energies.html"} = 1;

$key = q/1 0 8 3 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Evolvers.html%:%Evolvers%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Evolvers.html"} = 1;

$key = q/1 0 8 3 5 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Drivers.html%:%Drivers%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Drivers.html"} = 1;

$key = q/1 0 8 3 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|Field_Objects.html%:%Field Objects%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Field_Objects.html"} = 1;

$key = q/1 0 8 3 7 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '4%:%'."$dir".q|MIF_Support_Classes.html%:%MIF Support Classes%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}MIF_Support_Classes.html"} = 1;

$key = q/1 0 8 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '3%:%'."$dir".q|Contributed_Oxs_Ext_Child_C.html%:%Contributed Oxs_Ext Child Classes%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Contributed_Oxs_Ext_Child_C.html"} = 1;

$key = q/1 0 9 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0/;
$section_info{$key} = '2%:%'."$dir".q|Micromagnetic_Problem_Edito.html%:%Micromagnetic Problem Editor: mmProbEd%:%BGCOLOR="#FFFFFF",text="#000000",LINK="#0000FF",
             VLINK="#4498F0",ALINK="00FFFF",
             STYLE="width:98.5%; max-width:none; margin:8px;"| unless ($section_info{$key}); 
$noresave{$key} = "$nosave";
$done{"${dir}Micromagnetic_Problem_Edito.html"} = 1;

1;

