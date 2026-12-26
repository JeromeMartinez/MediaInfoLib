/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// From https://netpbm.sourceforge.net/doc/pbm.html, pgm.html, ppm.html,
// pam.html and pfm.html
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
// Pre-compilation
#include "MediaInfo/PreComp.h"
#ifdef __BORLANDC__
    #pragma hdrstop
#endif
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/Setup.h"
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#if defined(MEDIAINFO_NETPBM_YES)
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/Image/File_Netpbm.h"
//---------------------------------------------------------------------------

namespace MediaInfoLib
{

//***************************************************************************
// Infos
//***************************************************************************

//---------------------------------------------------------------------------
static const char* Netpbm_Format(int8u Type)
{
    switch (Type)
    {
        case '1' :
        case '4' : return "PBM";
        case '2' :
        case '5' : return "PGM";
        case '3' :
        case '6' : return "PPM";
        case '7' : return "PAM";
        default  : return "PFM";
    }
}

//---------------------------------------------------------------------------
static const char* Netpbm_ColorSpace(int8u Type, const string& TuplType)
{
    switch (Type)
    {
        case '3' :
        case '6' :
        case 'F' : return "RGB";
        case '7' : break;
        default  : return "Y";
    }

    if (TuplType=="BLACKANDWHITE" || TuplType=="GRAYSCALE")
        return "Y";
    if (TuplType=="BLACKANDWHITE_ALPHA" || TuplType=="GRAYSCALE_ALPHA")
        return "YA";
    if (TuplType=="RGB")
        return "RGB";
    if (TuplType=="RGB_ALPHA")
        return "RGBA";
    if (TuplType=="CMYK")
        return "CMYK";
    if (TuplType=="CMYK_ALPHA")
        return "CMYKA";
    return "";
}

//---------------------------------------------------------------------------
static bool Netpbm_IsWhiteSpace(int8u Value)
{
    return Value==' ' || (Value>='\t' && Value<='\r');
}

//---------------------------------------------------------------------------
enum netpbm_code
{
    Code_Image,
    Code_Padding,
    Code_Junk,
};

//***************************************************************************
// Constructor/Destructor
//***************************************************************************

//---------------------------------------------------------------------------
File_Netpbm::File_Netpbm()
:File__Analyze()
{
    //Configuration
    ParserName="Netpbm";
    DataMustAlwaysBeComplete=false; //The raster is not parsed

    //Temp
    Width=0;
    Height=0;
    Depth=0;
    MaxVal=0;
    Data_Size=0;
    Scan_Size=0;
    Type=0;
    LittleEndian=false;
}

//***************************************************************************
// Buffer - File header
//***************************************************************************

//---------------------------------------------------------------------------
bool File_Netpbm::FileHeader_Begin()
{
    switch (Scan(Buffer, Buffer_Size))
    {
        case Scan_Ok :
            Accept();
            return true;
        case Scan_NeedMoreData :
            if (File_Offset+Buffer_Size<File_Size)
                return false;
            break;
        default :;
    }

    Reject();
    return false;
}

//***************************************************************************
// Buffer - Per element
//***************************************************************************

//---------------------------------------------------------------------------
void File_Netpbm::Header_Parse()
{
    //Whitespace between or after images
    const int8u* Data=Buffer+Buffer_Offset;
    size_t Size=(size_t)Element_Size;
    size_t Padding_Size=0;
    while (Padding_Size<Size && Netpbm_IsWhiteSpace(Data[Padding_Size]))
        Padding_Size++;
    if (Padding_Size)
    {
        Header_Fill_Code(Code_Padding, "Padding");
        Header_Fill_Size(Padding_Size);
        return;
    }

    //Image header
    scan_status Status=Scan(Data, Size);
    if (Status==Scan_NeedMoreData && File_Offset+Buffer_Offset+Size<File_Size)
    {
        Element_WaitForMoreData();
        return;
    }
    if (Status!=Scan_Ok)
    {
        Header_Fill_Code(Code_Junk, "Junk");
        Header_Fill_Size(File_Size-(File_Offset+Buffer_Offset));
        return;
    }

    //Parsing
    Skip_Local(2,                                               "Magic number");
    size_t Offset=2;
    for (size_t i=0; i<=Tokens.size(); i++)
    {
        size_t End=i<Tokens.size()?Tokens[i].Begin:Scan_Size;
        if (End>Offset)
        {
            bool IsComment=false;
            for (size_t j=Offset; j<End; j++)
                if (Data[j]=='#')
                    IsComment=true;
            Skip_XX(End-Offset,                                 IsComment?"Comment":"Separator");
        }
        if (i<Tokens.size())
        {
            Skip_Local(Tokens[i].End-Tokens[i].Begin,           Tokens[i].Name);
            Offset=Tokens[i].End;
        }
    }

    //Raster size
    int64u Remaining=File_Size-(File_Offset+Buffer_Offset+Scan_Size);
    if (Type<='3')
        Data_Size=Remaining; //Plain formats have only one image, size of the raster is not known without parsing it
    else
    {
        int64u Row_Size;
        switch (Type)
        {
            case '4' : Row_Size=(Width+7)/8; break;
            case 'F' : Row_Size=Width*12; break;
            case 'f' : Row_Size=Width*4; break;
            default  : Row_Size=Width*(Type=='5'?1:(Type=='6'?3:Depth))*(MaxVal>0xFF?2:1);
        }
        int64u Data_Size_Max=((int64u)-1)-(File_Offset+Buffer_Offset+Scan_Size); //Avoid overflow, such image is anyway bigger than the file
        Data_Size=Row_Size>Data_Size_Max/Height?Data_Size_Max:Row_Size*Height;
    }

    //Filling
    Header_Fill_Code(Code_Image, "Image");
    Header_Fill_Size(Scan_Size+Data_Size);
}

//---------------------------------------------------------------------------
void File_Netpbm::Data_Parse()
{
    switch (Element_Code)
    {
        case Code_Image :
            break;
        case Code_Padding :
            Skip_XX(Element_Size,                               "Padding");
            return;
        default :
            Trusted_IsNot("Invalid image header");
            Finish();
            return;
    }

    //Parsing
    Skip_XX(Element_Size,                                       "Data");

    FILLING_BEGIN();
        const char* Format=Netpbm_Format(Type);
        int64u BitDepth;
        switch (Type)
        {
            case '1' :
            case '4' : BitDepth=1; break;
            case 'F' :
            case 'f' : BitDepth=32; break;
            default  : BitDepth=1;
                       while (MaxVal>>BitDepth)
                           BitDepth++;
        }

        Stream_Prepare(Stream_Image);
        if (!StreamPos_Last)
            Fill(Stream_General, 0, General_Format, Format);
        Fill(Stream_Image, StreamPos_Last, Image_Format, Format);
        if (Type<='6')
            Fill(Stream_Image, StreamPos_Last, Image_Format_Settings, Type<='3'?"ASCII":"Binary");
        if (Type=='F' || Type=='f')
            Fill(Stream_Image, StreamPos_Last, Image_Format_Settings_Endianness, LittleEndian?"Little":"Big");
        Fill(Stream_Image, StreamPos_Last, Image_Width, Width);
        Fill(Stream_Image, StreamPos_Last, Image_Height, Height);
        Fill(Stream_Image, StreamPos_Last, Image_ColorSpace, Netpbm_ColorSpace(Type, TuplType));
        Fill(Stream_Image, StreamPos_Last, Image_BitDepth, BitDepth);
    FILLING_END();
}

//***************************************************************************
// Header scan
//***************************************************************************

//---------------------------------------------------------------------------
File_Netpbm::scan_status File_Netpbm::Scan(const int8u* Data, size_t Size)
{
    if (Size<1)
        return Scan_NeedMoreData;
    if (Data[0]!='P')
        return Scan_Invalid;
    if (Size<2)
        return Scan_NeedMoreData;
    Type=Data[1];
    switch (Type)
    {
        case '1' :
        case '2' :
        case '3' :
        case '4' :
        case '5' :
        case '6' :
        case 'F' :
        case 'f' :
            return Scan_Pnm(Data, Size);
        case '7' :
            return Scan_Pam(Data, Size);
        default  :
            return Scan_Invalid;
    }
}

//---------------------------------------------------------------------------
File_Netpbm::scan_status File_Netpbm::Scan_Pnm(const int8u* Data, size_t Size)
{
    static const char* const Names[]={"Width", "Height", "MaxVal"};
    static const char* const Names_Pfm[]={"Width", "Height", "Scale"};
    bool IsPfm=Type=='F' || Type=='f';
    size_t Count=(Type=='1' || Type=='4')?2:3;
    int64u Values[3]={0, 0, 1};
    string Scale;
    Tokens.clear();

    if (Size<3)
        return Scan_NeedMoreData;
    if (!Netpbm_IsWhiteSpace(Data[2]))
        return Scan_Invalid;
    size_t Pos=2;
    for (size_t i=0; i<Count; i++)
    {
        //Whitespace and comments
        size_t Separator_Begin=Pos;
        for (;;)
        {
            if (Pos>=Size)
                return Scan_NeedMoreData;
            if (Netpbm_IsWhiteSpace(Data[Pos]))
                Pos++;
            else if (Data[Pos]=='#')
            {
                while (Pos<Size && Data[Pos]!='\n' && Data[Pos]!='\r')
                    Pos++;
            }
            else
                break;
        }
        if (Pos==Separator_Begin)
            return Scan_Invalid;

        //Value
        size_t Value_Begin=Pos;
        if (IsPfm && i==2)
        {
            while (Pos<Size && ((Data[Pos]>='0' && Data[Pos]<='9') || Data[Pos]=='-' || Data[Pos]=='+' || Data[Pos]=='.' || Data[Pos]=='e' || Data[Pos]=='E'))
                Pos++;
            Scale.assign((const char*)Data+Value_Begin, Pos-Value_Begin);
        }
        else
        {
            int64u Value=0;
            while (Pos<Size && Data[Pos]>='0' && Data[Pos]<='9')
            {
                Value=Value*10+(Data[Pos]-'0');
                if (Value>0x7FFFFFFF) //Same limit as the Netpbm library
                    return Scan_Invalid;
                Pos++;
            }
            Values[i]=Value;
        }
        if (Pos>=Size)
            return Scan_NeedMoreData;
        if (Pos==Value_Begin)
            return Scan_Invalid;
        Tokens.push_back({Value_Begin, Pos, IsPfm?Names_Pfm[i]:Names[i]});
    }

    //A single whitespace character before the raster
    if (!Netpbm_IsWhiteSpace(Data[Pos]))
        return Scan_Invalid;
    Scan_Size=Pos+1;

    Width=Values[0];
    Height=Values[1];
    Depth=1;
    MaxVal=IsPfm?0:Values[2];
    TuplType.clear();
    if (!Width || !Height || (!IsPfm && (!MaxVal || MaxVal>0xFFFF)))
        return Scan_Invalid;
    if (IsPfm)
    {
        float64 Scale_Value=Ztring().From_UTF8(Scale).To_float64();
        if (!Scale_Value)
            return Scan_Invalid;
        LittleEndian=Scale_Value<0;
    }

    return Scan_Ok;
}

//---------------------------------------------------------------------------
File_Netpbm::scan_status File_Netpbm::Scan_Pam(const int8u* Data, size_t Size)
{
    Width=0;
    Height=0;
    Depth=0;
    MaxVal=0;
    TuplType.clear();
    Tokens.clear();

    if (Size<3)
        return Scan_NeedMoreData;
    if (Data[2]!='\n')
        return Scan_Invalid;
    size_t Pos=3;
    for (;;)
    {
        //Line
        size_t Line_End=Pos;
        while (Line_End<Size && Data[Line_End]!='\n')
            Line_End++;
        if (Line_End>=Size)
            return Scan_NeedMoreData;
        size_t Begin=Pos;
        while (Begin<Line_End && Netpbm_IsWhiteSpace(Data[Begin]))
            Begin++;
        size_t End=Line_End;
        while (End>Begin && Netpbm_IsWhiteSpace(Data[End-1]))
            End--;
        Pos=Line_End+1;
        if (Begin==End || Data[Begin]=='#')
            continue;

        //Keyword and value
        size_t Keyword_End=Begin;
        while (Keyword_End<End && !Netpbm_IsWhiteSpace(Data[Keyword_End]))
            Keyword_End++;
        size_t Value_Begin=Keyword_End;
        while (Value_Begin<End && Netpbm_IsWhiteSpace(Data[Value_Begin]))
            Value_Begin++;
        string Keyword((const char*)Data+Begin, Keyword_End-Begin);
        const char* Name;
        int64u* Value=nullptr;
        bool IsEnd=false;
        if (Keyword=="ENDHDR")
        {
            Name="ENDHDR";
            IsEnd=true;
        }
        else if (Keyword=="TUPLTYPE")
        {
            Name="TUPLTYPE";
            if (!TuplType.empty())
                TuplType+=' ';
            TuplType.append((const char*)Data+Value_Begin, End-Value_Begin);
        }
        else if (Keyword=="WIDTH")
        {
            Name="WIDTH";
            Value=&Width;
        }
        else if (Keyword=="HEIGHT")
        {
            Name="HEIGHT";
            Value=&Height;
        }
        else if (Keyword=="DEPTH")
        {
            Name="DEPTH";
            Value=&Depth;
        }
        else if (Keyword=="MAXVAL")
        {
            Name="MAXVAL";
            Value=&MaxVal;
        }
        else
            return Scan_Invalid;
        if (Value)
        {
            if (Value_Begin==End)
                return Scan_Invalid;
            *Value=0;
            for (size_t i=Value_Begin; i<End; i++)
            {
                if (Data[i]<'0' || Data[i]>'9')
                    return Scan_Invalid;
                *Value=*Value*10+(Data[i]-'0');
                if (*Value>0x7FFFFFFF) //Same limit as the Netpbm library
                    return Scan_Invalid;
            }
        }
        Tokens.push_back({Begin, End, Name});
        if (IsEnd)
            break;
    }
    Scan_Size=Pos;

    if (!Width || !Height || !Depth || !MaxVal || MaxVal>0xFFFF)
        return Scan_Invalid;

    return Scan_Ok;
}

} //NameSpace

#endif //MEDIAINFO_NETPBM_YES
