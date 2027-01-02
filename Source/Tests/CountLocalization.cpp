/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "MediaInfo/MediaInfo.h"
#include "MediaInfo/MediaInfo_Config.h"
#include "MediaInfo/CountPlural.h"
#include "MediaInfo/Variant.h"
#include "ZenLib/ZtringListList.h"
#include <algorithm>
#include <clocale>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <vector>

namespace MediaInfoLib
{
void MediaInfo_Config_DefaultLanguage(InfoTable &Info);
}

using namespace MediaInfoLib;
using namespace ZenLib;

namespace
{
size_t Checks=0;
size_t Failures=0;

Ztring Utf8(const std::string& Value)
{
    return Ztring().From_UTF8(Value);
}

void Equal(const char* Label, const Ztring& Actual, const Ztring& Expected)
{
    ++Checks;
    if (Actual==Expected)
        return;
    ++Failures;
    std::cerr << Label << ": expected [" << Expected.To_UTF8()
              << "], got [" << Actual.To_UTF8() << "]\n";
}

void Check(const char* Label, bool Value)
{
    Equal(Label, Value ? __T("true") : __T("false"), __T("true"));
}

Ztring Catalog(const std::string& Directory, const char* Locale)
{
    std::ifstream Input((Directory+"/"+Locale+".csv").c_str(), std::ios::binary);
    Check("catalog available", Input.good());
    return Utf8(std::string(std::istreambuf_iterator<char>(Input), std::istreambuf_iterator<char>()));
}

// Catalog with another line, which has the end of line of the catalog
Ztring With(const Ztring& Catalog, const Ztring& Line)
{
    return Catalog+(Catalog.find(__T('\r'))==Ztring::npos?__T("\n"):__T("\r\n"))+Line;
}

void Load(const Ztring& Catalog)
{
    MediaInfo::Option_Static(__T("Language"), Catalog);
}

Ztring Message(const char* Name, const Ztring& Count, const char* Kind="Audio", const Ztring& Formats=__T("AAC"))
{
    ZtringListList Request;
    Request(0, 0)=__T("Message"); Request(0, 1)=Utf8(Name);
    Request(1, 0)=__T("Count"); Request(1, 1)=Count;
    if (std::string(Name)!="FileCount")
    {
        Request(2, 0)=__T("Kind"); Request(2, 1)=Utf8(Kind);
        if (std::string(Name)=="StreamSummary")
        {
            Request(3, 0)=__T("Formats"); Request(3, 1)=Formats;
        }
    }
    return MediaInfo::Option_Static(__T("Language_Format"), Request.Read());
}

Ztring Unit(const Ztring& Count, const Ztring& Name=__T(" channel"), bool Invariant=false)
{
    return Utf8(Config.Language_Get(Count.To_UTF8(), Name.To_UTF8(), Invariant));
}

void Czech(const Ztring& Cs)
{
    Load(Cs);
    static const unsigned Counts[]={0,1,2,3,4,5,6,10,11,12,14,21,22,23,24,25,101,102};
    for (size_t I=0; I<sizeof(Counts)/sizeof(*Counts); ++I)
    {
        const unsigned N=Counts[I];
        const Ztring Number=Ztring::ToZtring(N);
        const size_t Form=N==1 ? 0 : N>=2 && N<=4 ? 1 : 2;
        static const Char* Audio[]={__T(" zvukov\u00FD stream"), __T(" zvukov\u00E9 streamy"), __T(" zvukov\u00FDch stream\u016F")};
        static const Char* Text[]={__T(" textov\u00FD stream"), __T(" textov\u00E9 streamy"), __T(" textov\u00FDch stream\u016F")};
        static const Char* Files[]={__T(" soubor"), __T(" soubory"), __T(" soubor\u016F")};
        static const Char* Channels[]={__T(" kan\u00E1l"), __T(" kan\u00E1ly"), __T(" kan\u00E1l\u016F")};
        Equal("Czech audio stream count", Message("StreamCount", Number), Number+Audio[Form]);
        Equal("Czech text stream count", Message("StreamCount", Number, "Text"), Number+Text[Form]);
        Equal("Czech file count", Message("FileCount", Number), Number+Files[Form]);
        Equal("Czech channel count", Unit(Number), Number+Channels[Form]);
    }
    Equal("Czech full summary", Message("StreamSummary", __T("6")), __T("6 zvukov\u00FDch stream\u016F: AAC"));
    Equal("empty formats", Message("StreamSummary", __T("6"), "Audio", Ztring()), __T("6 zvukov\u00FDch stream\u016F: "));
    Equal("Czech negative zero", Unit(__T("-0")), __T("-0 kan\u00E1l\u016F"));
    Equal("Czech decimal genitive singular", Unit(__T("1.5")), __T("1,5 kan\u00E1lu"));
    Equal("Czech visible fraction digits", Unit(__T("1.0")), __T("1,0 kan\u00E1lu"));
    Equal("invalid numeric text", Unit(__T("unknown")), __T("unknown"));
    Equal("invalid numeric exponent", Unit(__T("1e2")), __T("1e2"));
    Equal("legacy expression inflected unit", Unit(__T("2 / 3")), __T("2 / 3"));
    Equal("invariant expression is literal", Unit(__T("2 / 3"), __T(" dB")), __T("2 / 3 dB"));
    Equal("explicit zero message", Unit(__T("0"), __T(" dB")), __T("0 dB"));
    Equal("whole zero message", Unit(__T("0"), __T(" warppoint")), __T("\u017D\u00E1dn\u00E9 body deformace"));
    Equal("frame rate with its fraction", Unit(__T("29.97 (30000/1001)"), __T(" fps")), __T("29,97 (30000/1001) FPS"));
    Equal("legacy literal unit", Unit(__T("6"), __T(" unknown-unit")), __T("6 unknown-unit"));
    Equal("uncatalogued invariant TiB", Unit(__T("6"), __T(" TiB"), true), __T("6 TiB"));
    Equal("uncatalogued luminance unit", Unit(__T("6"), __T(" cd/m2")), __T("6 cd/m2"));
}

void Categories(const Ztring& Catalog, const char* Locale, const unsigned* Counts, const char* const* Expected, size_t Size)
{
    // Marker patterns test the production lookup and selector without inventing translations.
    ZtringListList Marked(Catalog);
    static const char* Categories[]={"zero", "one", "two", "few", "many", "other"};
    for (size_t I=0; I<6; ++I)
        Marked(Utf8(std::string("FileCount.")+Categories[I]))=Utf8(std::string("{count} ")+Categories[I]);
    Load(Marked.Read());
    for (size_t I=0; I<Size; ++I)
    {
        const Ztring Count=Ztring::ToZtring(Counts[I]);
        Equal(Locale, Message("FileCount", Count), Count+__T(" ")+Utf8(Expected[I]));
    }
}

Ztring MarkedUnits(const Ztring& Text)
{
    ZtringListList Marked(Text);
    for (size_t I=0; I<6; ++I)
    {
        const char* Category=CountPlural::Name((CountPlural::Category)I);
        Marked(Utf8(std::string(" channel.")+Category))=Utf8(std::string("{count} ")+Category);
    }
    Marked(__T("  Config_Text_ThousandsSeparator"))=__T("");
    Marked(__T("  Config_Text_FloatSeparator"))=__T(".");
    // A missing or invalid catalog rule must fail instead of using the locale fallback.
    Marked(__T("  Language_ISO639"))=__T("zz");
    return Marked.Read();
}

void Selector(const std::string& Directory)
{
    using namespace CountPlural;
    struct Case { const char* Locale; const char* Count; Category Expected; };
    // Fixed examples exercise boundaries, visible decimals and language differences.
    static const Case Cases[]={
        {"en","0",Other}, {"en","1",One}, {"en","2",Other},
        {"en","1.0",Other}, {"en","0001",One}, {"en","+1",One}, {"en","-1",One},
        {"de","1.00",Other}, {"gl","1.0",Other}, {"nl","1",One}, {"sv","1.0",Other},
        {"bg","1.0",One}, {"el","1.00",One}, {"eu","1.5",Other},
        {"hu","1.0",One}, {"ka","1",One}, {"sq","1.0",One}, {"tr","1.0",One},
        {"cs","0",Other}, {"cs","1",One}, {"cs","4",Few}, {"cs","5",Other},
        {"cs","21",Other}, {"cs","22",Other}, {"cs","1.0",Many}, {"cs","2.50",Many},
        {"sk","2",Few}, {"sk","5.0",Many},
        {"pl","1",One}, {"pl","12",Many}, {"pl","14",Many}, {"pl","21",Many},
        {"pl","22",Few}, {"pl","24",Few}, {"pl","25",Many}, {"pl","101",Many},
        {"pl","102",Few}, {"pl","1.0",Other},
        {"ru","11",Many}, {"ru","21",One}, {"ru","22",Few}, {"ru","25",Many},
        {"ru","101",One}, {"ru","102",Few}, {"ru","-21",One}, {"ru","1.0",Other},
        {"ru","18446744073709551621",One}, {"ru","18446744073709551622",Few},
        {"ru","18446744073709551611",Many}, {"uk","21",One}, {"uk","22",Few},
        {"be","1.0",One}, {"be","2.0",Few}, {"be","11.0",Many}, {"be","1.1",Other},
        {"hr","1",One}, {"hr","2",Few}, {"hr","11",Other}, {"hr","21",One},
        {"hr","1.1",One}, {"hr","1.2",Few}, {"hr","1.11",Other},
        {"hr","1.20",Other}, {"hr","2.0",Other}, {"hr","0.21",One},
        {"lt","1",One}, {"lt","9",Few}, {"lt","10",Other}, {"lt","11",Other},
        {"lt","19",Other}, {"lt","21",One}, {"lt","22",Few},
        {"lt","1.0",One}, {"lt","1.5",Many}, {"lt","0.01",Many},
        {"ro","0",Few}, {"ro","1",One}, {"ro","19",Few}, {"ro","20",Other},
        {"ro","100",Other}, {"ro","101",Few}, {"ro","119",Few}, {"ro","120",Other},
        {"ro","1.0",Few}, {"ro","2.5",Few},
        {"ar","0",Zero}, {"ar","1",One}, {"ar","2",Two}, {"ar","3",Few},
        {"ar","10",Few}, {"ar","11",Many}, {"ar","99",Many}, {"ar","100",Other},
        {"ar","102",Other}, {"ar","103",Few}, {"ar","111",Many},
        {"ar","1.0",One}, {"ar","3.0",Few}, {"ar","3.1",Other}, {"ar","-0",Zero},
        {"da","0",Other}, {"da","0.5",One}, {"da","1.0",One},
        {"da","1.5",One}, {"da","2.5",Other},
        {"fa","0",One}, {"fa","0.5",One}, {"fa","1.0",One}, {"fa","1.5",Other},
        {"hy","0",One}, {"hy","1.5",One}, {"hy","2",Other},
        {"fr","0",One}, {"fr","1.5",One}, {"fr","2",Other}, {"fr","1000000",Many},
        {"fr","1000001",Other}, {"fr","1000000.0",Other},
        {"es","0",Other}, {"es","1.0",One}, {"es","1000000",Many},
        {"ca","1.0",Other}, {"ca","1000000",Many}, {"it","1.0",Other}, {"it","2000000",Many},
        {"pt-BR","0",One}, {"pt-BR","1.5",One}, {"pt-BR","1000000",Many},
        {"pt-PT","0",Other}, {"pt-PT","1",One}, {"pt-PT","1.0",Other},
        {"pt-Latn-PT","0",Other}, {"pt-Latn-BR","0",One}, {"pt","0",Other},
        {"pt-PT","1000000",Many}, {"pt-PT","1000000.0",Other},
        {"id","1",Other}, {"ja","1",Other}, {"ko","1",Other}, {"th","1",Other}, {"zh","1",Other},
        {"CS_cz","3",Few}, {"RU-ru","21",One}, {"zh-Hant-TW","1",Other},
        {"PT_pt","0",Other}, {"pt-AO","0",Other},
        {"hr","0.0000000000000000000000000000000000000000000000021",One},
        {"hr","0.0000000000000000000000000000000000000000000000011",Other},
        {"lt","0.0000000000000000000000000000000000000000000000001",Many},
        {"en","999999999999999999999999999999999999999999999999999",Other},
        {"en","1.0000000000000000000000000000000000000000000000000",Other}
    };
    std::map<std::string, Ztring> Catalogs;
    for (size_t I=0; I<sizeof(Cases)/sizeof(*Cases); ++I)
    {
        const Case& C=Cases[I];
        const Result Actual=Select(C.Locale, C.Count);
        const std::string Label=std::string("selector ")+C.Locale+" "+C.Count;
        Equal(Label.c_str(), Utf8(!Actual.Valid ? "invalid" : !Actual.KnownLocale ? "unknown locale" : Name(Actual.Value)), Utf8(Name(C.Expected)));

        std::string File=C.Locale;
        for (size_t J=0; J<File.size(); ++J)
        {
            if (File[J]>='A' && File[J]<='Z') File[J]+='a'-'A';
            if (File[J]=='_') File[J]='-';
        }
        if (File.substr(0, 2)=="pt") File=File.find("-br")!=std::string::npos ? "pt-BR" : "pt";
        else if (File.substr(0, 2)=="zh") File="zh-TW";
        else File=File.substr(0, File.find('-'));
        if (Catalogs.find(File)==Catalogs.end())
            Catalogs[File]=MarkedUnits(Catalog(Directory, File.c_str()));
        Load(Catalogs[File]);
        Equal(("catalog "+Label).c_str(), Unit(Utf8(C.Count)), Utf8(std::string(C.Count)+" "+Name(C.Expected)));
    }
    static const char* Invalid[]={"", "+", "-", ".1", "1.", " 1", "1 ", "1e2", "1,5", "1/2", "--1", "1.2.3", "NaN", "inf"};
    for (size_t I=0; I<sizeof(Invalid)/sizeof(*Invalid); ++I)
    {
        const Result Actual=Select("en", Invalid[I]);
        const std::string Label=std::string("invalid count [")+Invalid[I]+"]";
        Check(Label.c_str(), !Actual.Valid && Actual.KnownLocale && Actual.Value==Other);
    }
    static const char* Unknown[]={"", "zz", "cy", "en@US", "en US", "en.US", "-en", "en-", "en--US"};
    for (size_t I=0; I<sizeof(Unknown)/sizeof(*Unknown); ++I)
    {
        const Result Actual=Select(Unknown[I], "1");
        const std::string Label=std::string("unsupported locale [")+Unknown[I]+"]";
        Check(Label.c_str(), Actual.Valid && !Actual.KnownLocale && Actual.Value==Other && !KnownLocale(Unknown[I]));
    }
}

void ShippedCatalogs(const std::string& Directory)
{
    struct Case { const char* Locale; const char* Six; };
    static const Case Cases[]={
        {"ar","few"}, {"be","many"}, {"bg","other"}, {"ca","other"}, {"cs","other"},
        {"da","other"}, {"de","other"}, {"en","other"}, {"es","other"}, {"eu","other"},
        {"fa","other"}, {"fr","other"}, {"gl","other"}, {"el","other"}, {"hr","other"},
        {"hu","other"}, {"hy","other"}, {"id","other"}, {"it","other"}, {"ja","other"},
        {"ka","other"}, {"ko","other"}, {"lt","few"}, {"nl","other"}, {"pl","many"},
        {"pt-BR","other"}, {"pt","other"}, {"ro","few"}, {"ru","many"}, {"sk","other"},
        {"sq","other"}, {"sv","other"}, {"th","other"}, {"tr","other"}, {"uk","many"},
        {"zh-CN","other"}, {"zh-HK","other"}, {"zh-TW","other"}
    };
    // Read actual catalog metadata, including the historical pt identifier.
    const unsigned Counts[]={6};
    for (size_t I=0; I<sizeof(Cases)/sizeof(*Cases); ++I)
    {
        const char* Expected[]={Cases[I].Six};
        const Ztring Text=Catalog(Directory, Cases[I].Locale);
        ZtringListList Metadata(Text);
        Equal("shipped catalog declares plural rules", Metadata(__T("  Config_Text_PluralRules")), __T("1"));
        Categories(Text, Cases[I].Locale, Counts, Expected, 1);
        Load(MarkedUnits(Text));
        std::string Locale=Cases[I].Locale;
        for (unsigned N=0; N<=125; ++N)
        {
            const Ztring Count=Ztring::ToZtring(N);
            const std::string Label="catalog migration "+Locale+" "+Count.To_UTF8();
            const CountPlural::Result Previous=CountPlural::Select(Locale, Count.To_UTF8());
            Equal(Label.c_str(), Unit(Count), Count+__T(" ")+Utf8(CountPlural::Name(Previous.Value)));
        }
        static const char* Edges[]={"0.0", "1.0", "1.1", "1.20", "0.21", "2.5", "1000000", "1000000.0",
            "2000000", "18446744073709551621", "18446744073709551622", "18446744073709551611"};
        for (size_t J=0; J<sizeof(Edges)/sizeof(*Edges); ++J)
        {
            const std::string Label="catalog migration "+Locale+" "+Edges[J];
            const CountPlural::Result Previous=CountPlural::Select(Locale, Edges[J]);
            Equal(Label.c_str(), Unit(Utf8(Edges[J])), Utf8(std::string(Edges[J])+" "+CountPlural::Name(Previous.Value)));
        }
    }
}


void RuleExpressions()
{
    using namespace CountPlural;
    Rules Integer;
    Check("compile integer rule", Integer.Set(One, "v == 0 && i == 1"));
    Check("integer rule singular", Integer.Select("1").Value==One);
    Check("integer rule visible zero", Integer.Select("1.0").Value==Other);
    Check("integer rule invalid count", !Integer.Select("1e2").Valid);
    Check("compile precedence rule", Integer.Set(Few, "i == 2 || i == 3 && v == 0"));
    Check("OR accepts decimal left operand", Integer.Select("2.5").Value==Few);
    Check("AND binds tighter than OR", Integer.Select("3.5").Value==Other);
    Check("AND accepts integer right operand", Integer.Select("3").Value==Few);
    Check("compile grouped rule", Integer.Set(One, "(i == 1 || i == 2) && v == 0"));
    Check("group accepts integer", Integer.Select("2").Value==One);
    Check("group rejects visible fraction", Integer.Select("1.0").Value==Other);
    Check("rules are independent of locale", Integer.Select("1").KnownLocale);

    Rules Priority;
    Check("compile always true", Priority.Set(One, "true"));
    Check("compile earlier category", Priority.Set(Zero, "true"));
    Check("categories have fixed priority", Priority.Select("6").Value==Zero);
    Check("compile always false", Priority.Set(Zero, "false"));
    Check("false category is skipped", Priority.Select("6").Value==One);
    Check("other has no explicit rule", !Priority.Set(Other, "true"));
    Check("invalid category is rejected", !Priority.Set((Category)99, "true"));
    Check("empty expression clears category", Priority.Set(One, ""));
    Check("cleared category defaults to other", Priority.Select("6").Value==Other);

    Rules Fractions;
    Check("compile fractional ending", Fractions.Set(One, "v > 0 && f % 10 == 1 && f % 100 != 11"));
    Check("compile fractional range", Fractions.Set(Few, "v >= 1 && f % 10 >= 2 && f % 10 <= 4 && (f % 100 < 12 || f % 100 > 14)"));
    Check("fraction ending selects one", Fractions.Select("1.21").Value==One);
    Check("fraction ending exception", Fractions.Select("1.11").Value==Other);
    Check("fraction visible trailing zero", Fractions.Select("1.20").Value==Other);
    Check("fraction ending selects few", Fractions.Select("1.22").Value==Few);
    Check("fraction range exception", Fractions.Select("1.12").Value==Other);
    Check("fraction beyond 64 bits", Fractions.Select("0.18446744073709551621").Value==One);
    Check("fraction leading zeros", Fractions.Select("0.0000000000000000000000000000000000000000000000021").Value==One);
    Check("signed fractional rule", Fractions.Select("-1.21").Value==One);
    Check("integer has no visible fraction", Fractions.Select("21").Value==Other);

    Rules Large;
    Check("compile largest allowed modulus", Large.Set(One, "i % 1000000 == 1 && i > 1000000"));
    Check("modulo beyond 64 bits", Large.Select("18446744073709551616000001").Value==One);
    Check("modulo beyond 64 bits mismatch", Large.Select("18446744073709551616000002").Value==Other);
    Check("leading zeros and explicit sign", Large.Select("+0001000001").Value==One);
    Check("modulo boundary", Large.Select("1").Value==Other);
    Check("compile operand comparisons", Large.Set(One, "i >= 1000000 && v <= 2 && f != 5"));
    Check("maximum allowed constant equality", Large.Select("1000000.00").Value==One);
    Check("fraction digit count comparison", Large.Select("1000000.005").Value==Other);
    Check("fraction integer comparison", Large.Select("1000000.05").Value==Other);
    Check("fraction zero without decimal", Large.Select("1000000").Value==One);

    static const char* Invalid[]={
        "i", "1", "i == -1", "i == 1000001", "i % 0 == 1", "i % 1000001 == 1",
        "i % == 1", "i / 2 == 1", "i + 1 == 2", "n == 1", "v = 0", "i == 1 &&",
        "i == 1 ||", "!true", "i == 1 & v == 0", "i == 1 | v == 0", "i == 1;true",
        "i == 1 trailing", "TRUE", "(i == 1", "i == 1)", "i == 1 ? true : false",
        "true false", "i == i", "i == 1 == 1", "i % 2 % 2 == 1",
        "true || invalid", "false && invalid", "true || i % 0 == 1", "i == 18446744073709551616"
    };
    for (size_t I=0; I<sizeof(Invalid)/sizeof(*Invalid); ++I)
    {
        Rules Replaced;
        Replaced.Set(One, "true");
        Replaced.Set(Few, "true");
        const std::string Label=std::string("invalid plural expression [")+Invalid[I]+"]";
        Check(Label.c_str(), !Replaced.Set(One, Invalid[I]));
        Check("invalid replacement clears only its own category", Replaced.Select("1").Value==Few);
    }
    Rules Limits;
    const std::string LongExpression="i == 1"+std::string(1018, ' ');
    Check("expression length limit accepted", Limits.Set(One, LongExpression));
    Check("expression length limit exceeded", !Limits.Set(One, LongExpression+" "));
    Check("parenthesis depth limit accepted", Limits.Set(One, std::string(16, '(')+"true"+std::string(16, ')')));
    Check("parenthesis depth limit exceeded", !Limits.Set(One, std::string(17, '(')+"true"+std::string(17, ')')));
    Check("empty rules default to other", Rules().Select("1").Value==Other);
}

Ztring Markers(const char* Locale, const Ztring& Metadata)
{
    ZtringListList Text;
    Text(__T("  Language_ISO639"))=Utf8(Locale);
    Text(__T("  Config_Text_ThousandsSeparator"))=__T("");
    Text(__T("  Config_Text_FloatSeparator"))=__T(".");
    for (size_t I=0; I<6; ++I)
    {
        const Ztring Category=Utf8(CountPlural::Name((CountPlural::Category)I));
        Text(__T("FileCount.")+Category)=__T("{count} ")+Category;
        Text(__T(" channel.")+Category)=__T("{count} ")+Category;
    }
    ZtringListList Entries(Metadata);
    for (size_t I=0; I<Entries.size(); ++I)
        if (!Entries[I].empty())
            Text(Entries[I][0])=Entries[I].size()>1?Entries[I][1]:Ztring();
    return Text.Read();
}

void CatalogRules()
{
    const Ztring SixIsOne=__T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6");
    Load(Markers("cs", SixIsOne));
    Equal("catalog rules override known locale", Message("FileCount", __T("6")), __T("6 one"));
    Equal("catalog rules replace all language categories", Message("FileCount", __T("2")), __T("2 other"));
    Load(Markers("zz", SixIsOne));
    Equal("catalog rules support unknown language", Message("FileCount", __T("6")), __T("6 one"));
    Equal("unknown language unit uses catalog rules", Unit(__T("6")), __T("6 one"));
    Load(Markers("zz", __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;v == 1 && f == 0\n  Config_Text_PluralRule.few;f % 10 == 2")));
    Equal("catalog visible decimal digits", Unit(__T("1.0")), __T("1.0 one"));
    Equal("catalog visible decimal zero count", Unit(__T("1.00")), __T("1.00 other"));
    Equal("catalog fractional operand", Unit(__T("1.22")), __T("1.22 few"));
    Equal("catalog fractional operand beyond 64 bits", Unit(__T("1.18446744073709551622")), __T("1.18446744073709551622 few"));
    Load(Markers("en", __T("  Config_Text_PluralRules;1")));
    Equal("empty valid rule set means other", Message("FileCount", __T("1")), __T("1 other"));
    Load(Markers("cs", __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;")));
    Equal("empty catalog category is disabled", Message("FileCount", __T("2")), __T("2 other"));

    Load(Markers("cs", SixIsOne));
    Equal("language switch loads first rule", Message("FileCount", __T("6")), __T("6 one"));
    Load(Markers("cs", __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 8")));
    Equal("reloading same locale replaces cached rules", Message("FileCount", __T("6")), __T("6 other"));
    Equal("reloading same locale compiles new rule", Message("FileCount", __T("8")), __T("8 one"));
    Load(Markers("cs", Ztring()));
    Equal("old catalog uses compatibility rules", Message("FileCount", __T("2")), __T("2 few"));
    Equal("old catalog discards prior metadata rules", Message("FileCount", __T("8")), __T("8 other"));
    Load(__T(""));
    Equal("default language clears cached rules", Message("FileCount", __T("1")), __T("1 file"));

    static const Char* Invalid[]={
        __T("  Config_Text_PluralRules;2\n  Config_Text_PluralRule.one;i == 6"),
        __T("  Config_Text_PluralRule.one;i == 6"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralRule.few;i % 0 == 1"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralLegacy;one=1"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralLegacy;one=5,other=3"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralLegacy;one=1,one=2,other=3"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralLegacy;bogus=1,other=3"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralRule.other;true"),
        __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\n  Config_Text_PluralRule.bogus;true")
    };
    for (size_t I=0; I<sizeof(Invalid)/sizeof(*Invalid); ++I)
    {
        Load(Markers("cs", Invalid[I]));
        Equal("malformed metadata falls back as a whole", Message("FileCount", __T("6")), __T("6 other"));
        Equal("malformed metadata retains old categories", Message("FileCount", __T("2")), __T("2 few"));
    }
    Load(Markers("zz", __T("  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;invalid")));
    Equal("invalid unknown-language rules use English", Message("FileCount", __T("6")), __T("6 files"));

    const Ztring Legacy=__T("  Language_ISO639;zz\n  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;v == 0 && i == 1\n  Config_Text_PluralRule.few;i == 2 || v > 0\n channel1; first\n channel2; second\n channel3; third");
    Load(Legacy);
    Equal("metadata without legacy map uses English legacy family", Unit(__T("1")), __T("1 channel"));
    const Ztring Mapping=__T("\n  Config_Text_PluralLegacy;one=2,few=1,other=3");
    Load(Legacy+Mapping);
    Equal("catalog legacy one mapping", Unit(__T("1")), __T("1 second"));
    Equal("catalog legacy few mapping", Unit(__T("2")), __T("2 first"));
    Equal("catalog legacy other mapping", Unit(__T("6")), __T("6 third"));
    Equal("catalog legacy decimals follow their category", Unit(__T("1.5")), __T("1.5 first"));
    Load(Legacy+__T("\n  Config_Text_PluralLegacy;one=0,few=1,other=0"));
    Equal("zero legacy mapping disables singular form", Unit(__T("1")), __T("1 channel"));
    Equal("zero other mapping disables plural form", Unit(__T("6")), __T("6 channels"));
    Equal("zero mapping preserves other categories", Unit(__T("2")), __T("2 first"));
    Load(Legacy+__T("\n  Config_Text_PluralLegacy;one=1,few=4,other=3\n channel4; fourth"));
    Equal("catalog form of decimal numbers", Unit(__T("1.5")), __T("1.5 fourth"));
    Load(Legacy+__T("\n  Config_Text_PluralLegacy;one=1,few=4,other=3"));
    Equal("missing decimal form uses the integer part", Unit(__T("1.5")), __T("1.5 first"));
    Equal("missing integer form uses English", Unit(__T("2")), __T("2 channels"));
    Load(Legacy+Mapping+__T("\n  Config_Text_PluralRule.zero;i == 0"));
    Equal("unmapped legacy category uses other mapping", Unit(__T("0")), __T("0 third"));
    Load(Legacy+Mapping+__T("\n channel0;NONE"));
    Equal("catalog metadata preserves exact zero message", Unit(__T("0")), __T("NONE"));
    Load(Legacy+__T("\n dB; dB"));
    Equal("catalog metadata preserves invariant unit", Unit(__T("1.5"), __T(" dB")), __T("1.5 dB"));
    Load(__T("  Language_ISO639;zz\n  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;i == 6\nFileCount.one;{count} LOCAL"));
    Equal("missing message uses English selection", Message("FileCount", __T("6")), __T("6 files"));
    Equal("missing unit uses English selection", Unit(__T("6")), __T("6 channels"));
}

void InvariantUnits()
{
    // Only an invariant unit is used after an expression, the legacy mapping gives the count of its forms.
    const Ztring Expression=__T("2 / 3");
    const Ztring Rules=__T("  Language_ISO639;zz\n  Config_Text_PluralRules;1\n  Config_Text_PluralRule.one;v == 0 && i == 1\n fps1; LOCAL\n fps2; LOCAL");
    const Ztring Two=Rules+__T("\n  Config_Text_PluralLegacy;one=1,other=2");
    Load(Two);
    Equal("2 forms with the same text", Unit(Expression, __T(" fps")), Expression+__T(" LOCAL"));
    Load(Two+__T("\n fps2; LOCALS"));
    Equal("2 forms with different texts", Unit(Expression, __T(" fps")), Expression+__T(" FPS"));
    const Ztring Three=Rules+__T("\n  Config_Text_PluralRule.few;v == 0 && i == 2\n  Config_Text_PluralLegacy;one=1,few=2,other=3");
    Load(Three);
    Equal("third form missing", Unit(Expression, __T(" fps")), Expression+__T(" FPS"));
    Load(Three+__T("\n fps3; LOCAL"));
    Equal("3 forms with the same text", Unit(Expression, __T(" fps")), Expression+__T(" LOCAL"));
    const Ztring Four=Rules+__T("\n  Config_Text_PluralRule.few;v == 0 && i == 2\n  Config_Text_PluralRule.many;v != 0\n  Config_Text_PluralLegacy;one=1,few=2,many=4,other=3\n fps3; LOCAL");
    Load(Four);
    Equal("form of decimal numbers missing", Unit(Expression, __T(" fps")), Expression+__T(" LOCAL"));
    Load(Four+__T("\n fps4; LOCAL"));
    Equal("4 forms with the same text", Unit(Expression, __T(" fps")), Expression+__T(" LOCAL"));
    Load(Four+__T("\n fps4; DECIMAL"));
    Equal("form of decimal numbers with a different text", Unit(Expression, __T(" fps")), Expression+__T(" FPS"));
    Equal("decimal number with the same text for the integers", Unit(__T("1.5"), __T(" fps")), __T("1.5 DECIMAL"));
    Load(Rules);
    Equal("3 forms without a mapping", Unit(Expression, __T(" fps")), Expression+__T(" FPS"));
    Load(Rules+__T("\n fps3; LOCAL"));
    Equal("3 forms with the same text without a mapping", Unit(Expression, __T(" fps")), Expression+__T(" LOCAL"));
}

void Fractions()
{
    // The number before the fraction has the separators and the plural form of a number alone.
    const Ztring Text=__T("  Language_ISO639;cs\n  Config_Text_FloatSeparator;,\n  Config_Text_ThousandsSeparator; \n fps1; one\n fps2; few\n fps3; other");
    Load(Text);
    Equal("decimal number with its fraction without its form", Unit(__T("2.5 (5/2)"), __T(" fps")), __T("2,5 (5/2) few"));
    Load(Text+__T("\n fps4; decimal"));
    Equal("decimal number with its fraction", Unit(__T("29.970 (30000/1001)"), __T(" fps")), __T("29,970 (30000/1001) decimal"));
    Equal("one with its fraction", Unit(__T("1 (24/24)"), __T(" fps")), __T("1 (24/24) one"));
    Equal("few with its fraction", Unit(__T("2 (48/24)"), __T(" fps")), __T("2 (48/24) few"));
    Equal("other with its fraction", Unit(__T("120 (24/30)"), __T(" fps")), __T("120 (24/30) other"));
    Equal("thousands with its fraction", Unit(__T("1198.801 (1200000/1001)"), __T(" fps")), __T("1 198,801 (1200000/1001) decimal"));
    Equal("thousands without decimals with its fraction", Unit(__T("1200 (1200000/1000)"), __T(" fps")), __T("1 200 (1200000/1000) other"));
    Equal("literal unit after a fraction", Unit(__T("29.970 (30000/1001)"), __T(" unknown-unit")), __T("29,970 (30000/1001) unknown-unit"));
    Load(Text+__T("\n fps.other;{count} NAMED"));
    Equal("named message with a fraction", Unit(__T("29.970 (30000/1001)"), __T(" fps")), __T("29,970 (30000/1001) NAMED"));
    Load(__T("  Language_ISO639;cs\n  Config_Text_FloatSeparator;,"));
    Equal("English unit after a fraction", Unit(__T("29.970 (30000/1001)"), __T(" fps")), __T("29,970 (30000/1001) FPS"));
}

void DecimalTexts()
{
    // Only a separator between 2 digits is the one of the language, without thousands separator
    const std::string Text="min: 0.0050 cd/m2, max: 1000 cd/m2", NotDecimals="BT.2020 .5 5. 1..2";
    Load(__T(""));
    Equal("English decimal text", Utf8(Config.Language_Get_Decimal(Text)), Utf8(Text));
    Load(__T("  Config_Text_FloatSeparator;,"));
    Equal("localized decimal text", Utf8(Config.Language_Get_Decimal(Text)), __T("min: 0,0050 cd/m2, max: 1000 cd/m2"));
    Equal("several decimals in a text", Utf8(Config.Language_Get_Decimal("1.5 / 2.25")), __T("1,5 / 2,25"));
    Equal("dots which are not decimal separators", Utf8(Config.Language_Get_Decimal(NotDecimals)), Utf8(NotDecimals));
    Check("empty decimal text", Config.Language_Get_Decimal(std::string()).empty());
}

void EnglishTexts()
{
    // The fields without "/String" have the English text whatever is the language, the text in the language is found from it
    Load(__T("  Language_ISO639;zz\n  Config_Text_FloatSeparator;,\n channel1; LOCAL\n channel2; LOCAL\nType_Cover_Back;LOCAL (back)\nLanguage_fr;LOCAL (fr)"));
    Equal("English text", Utf8(Config.Language_Get_Default("Type_Cover_Back")), __T("Cover (back)"));
    Equal("unknown English text", Utf8(Config.Language_Get_Default("Type_Unknown")), __T("Type_Unknown"));
    Equal("English unit", Utf8(Config.Language_Get_Default("1", " channel")), __T("1 channel"));
    Equal("English unit with decimals", Utf8(Config.Language_Get_Default("2.5", " channel")), __T("2.5 channels"));
    Equal("text from the English one", Utf8(Config.Language_Get_FromDefault("Type_", "Cover (back)")), __T("LOCAL (back)"));
    Equal("texts from the English ones", Utf8(Config.Language_Get_FromDefault("Type_", "Cover / Cover (back) / Unknown")), __T("Cover / LOCAL (back) / Unknown"));
    Equal("name of a language in the language", Utf8(Config.Iso639_Translate("fr")), __T("LOCAL (fr)"));
    Equal("name of a language in English", Utf8(Config.Iso639_Translate("fr", false)), __T("French"));
    Equal("name of a language with its country in the language", Utf8(Config.Language_Name_Get(std::vector<std::string>{"fr", "ca"})), __T("LOCAL (fr) (CA)"));
    Equal("name of a language with its country in English", Utf8(Config.Language_Name_Get(std::vector<std::string>{"fr", "CA"}, false)), __T("French (CA)"));
}

void EnglishTable(const std::string& Directory)
{
    // The table of the library has the plural configuration of the English catalog, and only its numbered forms
    ZtringListList En(Catalog(Directory, "en"));
    static const char* Rows[]={"  Config_Text_PluralRules", "  Config_Text_PluralRule.one", "  Config_Text_PluralLegacy"};
    for (size_t I=0; I<sizeof(Rows)/sizeof(*Rows); ++I)
        Equal("plural configuration of the English table", Utf8(Config.Language_Get_Default(Rows[I])), En(Utf8(Rows[I])));
    InfoTable Table;
    MediaInfo_Config_DefaultLanguage(Table);
    for (size_t Line=0; Line<Table.size(); ++Line)
    {
        std::string Key=Table.Text(Line, 0);
        if (Key.size()<3 || Key[0]!=' ' || Key[1]==' ' || Key[Key.size()-1]<'1' || Key[Key.size()-1]>'9')
            continue;
        const std::string Label="numbered form"+Key+" of the English table";
        const bool Used=Key[Key.size()-1]<='2';
        Key[Key.size()-1]='1'+'2'-Key[Key.size()-1]; // The other form
        Check(Label.c_str(), Used && Table.Find(Key)!=InfoTable::Unknown);
    }
}

void OtherLanguages(const std::string& Directory)
{
    const Ztring En=Catalog(Directory, "en");
    Load(En);
    Equal("English singular", Unit(__T("1")), __T("1 channel"));
    Equal("English plural", Unit(__T("2")), __T("2 channels"));
    Equal("English full summary", Message("StreamSummary", __T("2")), __T("2 audio streams: AAC"));
    Load(Catalog(Directory, "fr"));
    Equal("French legacy summary punctuation", Message("StreamSummary", __T("6")), __T("6 flux audio : AAC"));
    Equal("French legacy Sheet punctuation", Message("StreamSummaryMore", __T("6")), __T("6 flux audio, Voir ci-dessous"));
    const Ztring Pl=Catalog(Directory, "pl");
    Load(Pl);
    Equal("Polish 12", Unit(__T("12")), __T("12 kana\u0142\u00F3w"));
    Equal("Polish 22", Unit(__T("22")), __T("22 kana\u0142y"));
    const Ztring Ru=Catalog(Directory, "ru");
    Load(Ru);
    Equal("Russian 11", Unit(__T("11")), __T("11 \u043A\u0430\u043D\u0430\u043B\u043E\u0432"));
    Equal("Russian 21", Unit(__T("21")), __T("21 \u043A\u0430\u043D\u0430\u043B"));
    const Ztring Ja=Catalog(Directory, "ja");
    Load(Ja);
    for (unsigned I=0; I<3; ++I)
        Equal("Japanese invariant channel", Unit(Ztring::ToZtring(I)), Ztring::ToZtring(I)+__T("\u30C1\u30E3\u30F3\u30CD\u30EB"));
    const unsigned EnCounts[]={1,2}; const char* EnForms[]={"one","other"};
    const unsigned PlCounts[]={12,22}; const char* PlForms[]={"many","few"};
    const unsigned RuCounts[]={11,21}; const char* RuForms[]={"many","one"};
    const unsigned ArCounts[]={0,1,2,3,11,100}; const char* ArForms[]={"zero","one","two","few","many","other"};
    const unsigned JaCounts[]={0,1,2}; const char* JaForms[]={"other","other","other"};
    const Ztring Ar=Catalog(Directory, "ar");
    Load(Ar);
    Equal("Arabic singular without number", Unit(__T("1")), __T("\u0642\u0646\u0627\u0629"));
    Equal("Arabic dual without number", Unit(__T("2")), __T("\u0642\u0646\u0627\u062A\u0627\u0646"));
    Equal("Arabic plural of 3 to 10", Unit(__T("3")), __T("3 \u0642\u0646\u0648\u0627\u062A"));
    Equal("Arabic singular of 100", Unit(__T("100")), __T("100 \u0642\u0646\u0627\u0629"));
    Equal("Arabic accusative of 11 to 99", Unit(__T("11"), __T(" day")), __T("11 \u064A\u0648\u0645\u064B\u0627"));
    Equal("Arabic invariant unit", Unit(__T("2"), __T(" Byte")), __T("2 \u0628\u0627\u064A\u062A"));
    Categories(En, "English", EnCounts, EnForms, 2);
    Categories(Pl, "Polish", PlCounts, PlForms, 2);
    Categories(Ru, "Russian", RuCounts, RuForms, 2);
    Categories(Ar, "Arabic", ArCounts, ArForms, 6);
    Categories(Ja, "Japanese", JaCounts, JaForms, 3);
}

void FallbackAndArguments(const Ztring& Cs)
{
    Load(__T("  Language_ISO639;cs\n channel1; LOCAL\nFileCount.one;{count} LOCAL"));
    Equal("missing Czech unit falls back to English plural", Unit(__T("22")), __T("22 channels"));
    Equal("missing Czech message falls back to English plural", Message("FileCount", __T("22")), __T("22 files"));
    Load(__T("  Language_ISO639;cs\n  Config_Text_FloatSeparator;,\n channel1; LOCAL"));
    Equal("English fallback with Czech separators", Unit(__T("22.5")), __T("22,5 channels"));
    Load(__T("  Language_ISO639;cs\n channel3; LOCAL"));
    Equal("partial catalog inherits default grouping", Unit(__T("1000")), __T("1 000 LOCAL"));
    Load(__T("  Language_ISO639;cs\n  Config_Text_ThousandsSeparator;\n channel3; LOCAL"));
    Equal("explicit empty grouping is preserved", Unit(__T("1000")), __T("1000 LOCAL"));
    Load(__T("  Language_ISO639;cs\nFileCount.other;{bogus}"));
    Equal("unknown placeholder fallback", Message("FileCount", __T("22")), __T("22 files"));
    Load(__T("  Language_ISO639;cs\nFileCount.other;{count"));
    Equal("unclosed placeholder fallback", Message("FileCount", __T("22")), __T("22 files"));
    Load(__T("  Language_ISO639;cs\nFileCount.other;missing count"));
    Equal("missing count placeholder fallback", Message("FileCount", __T("22")), __T("22 files"));
    Load(__T("  Language_ISO639;ar\nFileCount.two;LOCAL\nFileCount.other;{count} LOCALS"));
    Equal("dual pattern without count", Message("FileCount", __T("2")), __T("LOCAL"));
    Equal("other pattern with count", Message("FileCount", __T("3")), __T("3 LOCALS"));
    Load(__T("  Language_ISO639;ar\nFileCount.other;LOCALS"));
    Equal("other pattern without count falls back", Message("FileCount", __T("3")), __T("3 files"));
    Load(__T("  Language_ISO639;cs\nFileCount.other;{count} {count}"));
    Equal("repeated placeholder fallback", Message("FileCount", __T("22")), __T("22 files"));
    Load(__T("  Language_ISO639;cs\nStreamSummary.Audio.other;{count} streams"));
    Equal("missing formats placeholder fallback", Message("StreamSummary", __T("22")), __T("22 audio streams: AAC"));
    Load(__T("  Language_ISO639;cs\nFileCount.other;{count} generic"));
    Equal("missing category uses translated other", Message("FileCount", __T("2")), __T("2 generic"));
    Load(__T("  Language_ISO639;cs\nFileCount.other;{{files}} {count}"));
    Equal("escaped braces", Message("FileCount", __T("2")), __T("{files} 2"));
    Equal("invalid negative file count", Message("FileCount", __T("-1")), Ztring());
    Equal("invalid decimal stream count", Message("StreamCount", __T("1.5")), Ztring());
    Equal("unknown stream kind", Message("StreamCount", __T("6"), "Bogus"), Ztring());
    Equal("duplicate argument", MediaInfo::Option_Static(__T("Language_Format"), __T("Message;FileCount\nCount;6\nCount;2")), Ztring());
    Equal("unexpected argument", MediaInfo::Option_Static(__T("Language_Format"), __T("Message;FileCount\nCount;6\nUnused;2")), Ztring());
    Load(__T("  Language_ISO639;zz\n channel1; LOCAL\n channel2; LOCAL\nFileCount.one;{count} LOCAL\nFileCount.other;{count} LOCAL"));
    Equal("unknown language ignores singular pattern", Message("FileCount", __T("1")), __T("1 file"));
    Equal("unknown language ignores plural pattern", Message("FileCount", __T("22")), __T("22 files"));
    Equal("unknown language ignores inflected unit", Unit(__T("22")), __T("22 channels"));
    Load(__T("  Language_ISO639;cy\nFileCount.one;{count} LOCAL\nFileCount.other;{count} LOCAL"));
    Equal("unsupported language falls back to English", Message("FileCount", __T("1")), __T("1 file"));
    Load(Cs);
    const Ztring Literal=__T("AAC; \"{count}\"\n{formats} %s");
    Equal("metadata remains literal", Message("StreamSummary", __T("6"), "Audio", Literal), __T("6 zvukov\u00FDch stream\u016F: ")+Literal);
    Load(__T(""));
    Equal("switch to English", Message("FileCount", __T("6")), __T("6 files"));
    Load(Cs);
    Equal("switch back to Czech", Message("FileCount", __T("6")), __T("6 soubor\u016F"));
    Load(__T("  Language_ISO639;cs\n channel.other;{count} kan\u00E1l\u016F\n channel.many;{count} kan\u00E1lu"));
    Equal("explicit Czech decimal pattern", Unit(__T("1.50")), __T("1.50 kan\u00E1lu"));
    Load(__T("  Language_ISO639;ru\n  Config_Text_ThousandsSeparator;\n channel1; one\n channel2; few\n channel3; many"));
    Equal("count beyond 32 bit", Unit(__T("4294967321")), __T("4294967321 one"));
    Equal("count beyond 64 bit", Unit(__T("18446744073709551621")), __T("18446744073709551621 one"));
    Equal("signed count", Unit(__T("-21")), __T("-21 one"));
    Equal("explicit positive count", Unit(__T("+21")), __T("+21 one"));
    Load(__T("  Language_ISO639;CS-CZ\n channel1; one\n channel2; few\n channel3; other"));
    Equal("uppercase locale identifier", Unit(__T("22")), __T("22 other"));
    Load(__T("  Language_ISO639;pt\nFileCount.one;{count} one\nFileCount.other;{count} other"));
    Equal("legacy pt means Portugal", Message("FileCount", __T("0")), __T("0 other"));
    Load(__T("  Language_ISO639;pt-BR\nFileCount.one;{count} one\nFileCount.other;{count} other"));
    Equal("Brazilian Portuguese zero", Message("FileCount", __T("0")), __T("0 one"));
    Load(__T("  Language_ISO639;gr\nFileCount.one;{count} one\nFileCount.other;{count} other"));
    Equal("legacy Greek identifier", Message("FileCount", __T("1")), __T("1 one"));
}

void DecimalForms(const std::string& Directory)
{
    // Catalogs without metadata: form of decimal numbers per language, form of the integer part without it
    static const char* Fourth[]={"cs", "sk", "lt", "pl", "be", "uk"};
    for (size_t I=0; I<sizeof(Fourth)/sizeof(*Fourth); ++I)
    {
        const Ztring Legacy=__T("  Language_ISO639;")+Utf8(Fourth[I])+__T("\n channel1; one\n channel2; few\n channel3; other");
        Load(Legacy+__T("\n channel4; decimal"));
        Equal((std::string("decimal form ")+Fourth[I]).c_str(), Unit(__T("1.5")), __T("1.5 decimal"));
        Load(Legacy);
        Equal((std::string("decimal without its form ")+Fourth[I]).c_str(), Unit(__T("2.5")), __T("2.5 few"));
    }
    Load(__T("  Language_ISO639;ru\n channel1; one\n channel2; few\n channel3; many"));
    Equal("Russian decimal uses the few form", Unit(__T("25.5")), __T("25.5 few"));
    Load(__T("  Language_ISO639;hr\n channel1; one\n channel2; few\n channel3; other"));
    Equal("Croatian decimal ending in 1", Unit(__T("1.1")), __T("1.1 one"));
    Equal("Croatian decimal ending in 2", Unit(__T("1.2")), __T("1.2 few"));
    Equal("Croatian decimal ending in 5", Unit(__T("1.5")), __T("1.5 other"));

    // Shipped catalogs
    struct Case { const char* Locale; const char* Count; const char* Name; const Char* Expected; };
    static const Case Cases[]={
        {"sk", "1.5", " channel", __T("1,5 kan\u00E1la")},
        {"pl", "1.5", " channel", __T("1,5 kana\u0142u")},
        {"uk", "1.5", " channel", __T("1,5 \u043A\u0430\u043D\u0430\u043B\u0443")},
        {"be", "1.5", " channel", __T("1,5 \u043A\u0430\u043D\u0430\u043B\u0430")},
        {"lt", "1.5", " channel", __T("1,5 kanalo")},
        {"ru", "1.5", " channel", __T("1,5 \u043A\u0430\u043D\u0430\u043B\u0430")},
        {"ru", "1.5", " text stream", __T("1,5 \u0442\u0435\u043A\u0441\u0442\u043E\u0432\u043E\u0433\u043E \u043F\u043E\u0442\u043E\u043A\u0430")},
        {"hr", "1.1", " channel", __T("1,1 kanal")},
        {"hr", "1.5", " channel", __T("1,5 kanala")},
        {"ru", "25.000", " fps", __T("25,000 \u043A\u0430\u0434\u0440\u0430/\u0441\u0435\u043A")},
        {"uk", "25.000", " fps", __T("25,000 \u043A\u0430\u0434\u0440\u0443/\u0441\u0435\u043A")},
        {"be", "29.970", " fps", __T("29,970 \u043A\u0430\u0434\u0440\u0430/\u0441\u0435\u043A")},
        {"be", "25.000", " fps", __T("25,000 \u043A\u0430\u0434\u0440\u0430\u045E/\u0441\u0435\u043A")}, // CLDR n operand: whole value
        {"pl", "70.0", " Byte", __T("70,0 bajta")},
        {"en", "29.970 (30000/1001)", " fps", __T("29.970 (30000/1001) FPS")},
        {"fr", "29.970 (30000/1001)", " fps", __T("29,970 (30000/1001) im/s")},
        {"ru", "29.970 (30000/1001)", " fps", __T("29,970 (30000/1001) \u043A\u0430\u0434\u0440\u0430/\u0441\u0435\u043A")},
        {"uk", "29.970 (30000/1001)", " fps", __T("29,970 (30000/1001) \u043A\u0430\u0434\u0440\u0443/\u0441\u0435\u043A")}
    };
    for (size_t I=0; I<sizeof(Cases)/sizeof(*Cases); ++I)
    {
        Load(Catalog(Directory, Cases[I].Locale));
        const std::string Label=std::string("shipped decimal form ")+Cases[I].Locale+" "+Cases[I].Count+Cases[I].Name;
        Ztring Expected=Cases[I].Expected;
        Expected.replace(std::string(Cases[I].Count).find('.'), 1, Utf8(Config.Language_Get("  Config_Text_FloatSeparator"))); // The separator is the choice of the catalog
        Equal(Label.c_str(), Unit(Utf8(Cases[I].Count), Utf8(Cases[I].Name)), Expected);
    }
}

void Le(std::vector<int8u>& Bytes, size_t Offset, unsigned Value, size_t Width)
{
    for (size_t I=0; I<Width; ++I)
        Bytes[Offset+I]=(int8u)(Value>>(I*8));
}

// Rating of 196/255, back cover and genre number 17
std::string Id3v2()
{
    static const char Rating[]="Player\0\xC4", Picture[]="\0image/png\0\x04\0\x89PNG";
    std::string Frames;
    Frames+=std::string("POPM\0\0\0\x08\0\0", 10)+std::string(Rating, sizeof(Rating)-1);
    Frames+=std::string("APIC\0\0\0\x11\0\0", 10)+std::string(Picture, sizeof(Picture)-1);
    Frames+=std::string("TCON\0\0\0\x03\0\0\0", 11)+"17";
    return std::string("ID3\x03\0\0\0\0\0", 9)+(char)Frames.size()+Frames;
}

std::vector<int8u> Wave()
{
    const std::string Tags=Id3v2();
    const unsigned DataSize=22*2*100, BextSize=602, Bext=36, DataPos=Bext+8+BextSize, TagsPos=DataPos+8+DataSize;
    std::vector<int8u> Bytes(TagsPos+8+Tags.size()+Tags.size()%2, 0);
    const char* Riff="RIFF"; const char* Wave="WAVEfmt "; const char* Data="data"; const char* BextName="bext";
    for (size_t I=0; I<4; ++I) { Bytes[I]=Riff[I]; Bytes[Bext+I]=BextName[I]; Bytes[DataPos+I]=Data[I]; }
    for (size_t I=0; I<8; ++I) Bytes[8+I]=Wave[I];
    Le(Bytes, 4, (unsigned)Bytes.size()-8, 4); Le(Bytes, 16, 16, 4); Le(Bytes, 20, 1, 2);
    Le(Bytes, 22, 22, 2); Le(Bytes, 24, 48000, 4); Le(Bytes, 28, 48000*22*2, 4);
    Le(Bytes, 32, 22*2, 2); Le(Bytes, 34, 16, 2); Le(Bytes, DataPos+4, DataSize, 4);
    Le(Bytes, Bext+4, BextSize, 4); Le(Bytes, Bext+8+346, 2, 2); // Version
    Le(Bytes, Bext+8+412, (unsigned)-2350, 2); // Loudness value -23.50
    for (size_t I=414; I<422; I+=2) Le(Bytes, Bext+8+I, 0x7FFF, 2); // Other loudness values not set
    const std::string TagsName="id3 ";
    std::copy(TagsName.begin(), TagsName.end(), Bytes.begin()+TagsPos);
    Le(Bytes, TagsPos+4, (unsigned)Tags.size(), 4);
    std::copy(Tags.begin(), Tags.end(), Bytes.begin()+TagsPos+8);
    return Bytes;
}

// Subtitles in Canadian French
std::vector<int8u> Ttml()
{
    const std::string Text="<tt xmlns=\"http://www.w3.org/ns/ttml\" xml:lang=\"fr-CA\"><body><div><p begin=\"00:00:01.000\" end=\"00:00:02.500\">Text</p></div></body></tt>";
    return std::vector<int8u>(Text.begin(), Text.end());
}

// Image with a density and camera settings
std::vector<int8u> Tiff()
{
    struct Entry { unsigned Tag, Type, Value, Denominator; }; // 3: 16-bit, 4: 32-bit, 5: fraction, 10: signed fraction
    static const Entry Image[]={{0x0100, 3, 16, 0}, {0x0101, 3, 16, 0}, {0x0103, 3, 1, 0}, {0x011A, 5, 145, 2}, {0x011B, 5, 145, 2}, {0x0128, 3, 2, 0}, {0x8769, 4, 0, 0}};
    static const Entry Exif[]={{0x829A, 5, 3, 2}, {0x829D, 5, 28, 10}, {0x9204, 10, (unsigned)-33, 100}, {0x920A, 5, 605, 10}};
    const size_t ImageSize=sizeof(Image)/sizeof(*Image), ExifSize=sizeof(Exif)/sizeof(*Exif);
    std::vector<int8u> Bytes(8, 0);
    Bytes[0]='I'; Bytes[1]='I'; Le(Bytes, 2, 42, 2); Le(Bytes, 4, 8, 4);
    for (size_t Ifd=0; Ifd<2; ++Ifd)
    {
        const Entry* Entries=Ifd?Exif:Image;
        const size_t Size=Ifd?ExifSize:ImageSize, Begin=Bytes.size();
        size_t Data=Begin+2+Size*12+4;
        for (size_t I=0; I<Size; ++I)
            Data+=Entries[I].Denominator?8:0;
        Bytes.resize(Data);
        Le(Bytes, Begin, (unsigned)Size, 2);
        for (size_t I=Size; I--;)
        {
            const size_t Offset=Begin+2+I*12;
            Le(Bytes, Offset, Entries[I].Tag, 2); Le(Bytes, Offset+2, Entries[I].Type, 2); Le(Bytes, Offset+4, 1, 4);
            Le(Bytes, Offset+8, Entries[I].Tag==0x8769?(unsigned)Bytes.size():Entries[I].Value, 4);
            if (Entries[I].Denominator)
            {
                Data-=8;
                Le(Bytes, Offset+8, (unsigned)Data, 4); Le(Bytes, Data, Entries[I].Value, 4); Le(Bytes, Data+4, Entries[I].Denominator, 4);
            }
        }
    }
    return Bytes;
}

// Big endian number
std::string Be(int64u Value, size_t Size)
{
    std::string Bytes;
    while (Size--)
        Bytes+=(char)(Value>>(8*Size));
    return Bytes;
}

// Camera metadata (SMPTE RDD 18)
std::vector<int8u> Mxf()
{
    const auto Set=[](int64u Begin, int64u End, const std::string& Value) { return Be(Begin, 8)+Be(End, 8)+Be(0x83, 1)+Be(Value.size(), 3)+Value; };
    const auto Item=[](unsigned Tag, const std::string& Value) { return Be(Tag, 2)+Be(Value.size(), 2)+Value; };
    const std::string Partition=Be(1, 2)+Be(3, 2)+Be(1, 4)+std::string(56, 0)+Be(0x060E2B3404010101, 8)+Be(0x0D01020101010900, 8)+Be(0, 4)+Be(16, 4); // Version 1.3
    const std::string Camera=Item(0x8106, Be(24000, 4)+Be(1001, 4))
                            +Item(0x8109, Be(1, 4)+Be(50, 4))
                            +Item(0x810A, Be(1250, 2))
                            +Item(0x8110, Be(905, 2))
                            +Item(0x8111, Be(5, 4)+Be(4, 4))
                            +Item(0x8114, "Camera 1.10");
    const std::string File=Set(0x060E2B3402050101, 0x0D01020101020400, Partition)+Set(0x060E2B3402530101, 0x0C02010102010000, Camera);
    return std::vector<int8u>(File.begin(), File.end());
}

// Gamma, mastering display with unusual primaries, SMPTE ST 2094-50 and gain map metadata
std::vector<int8u> Png()
{
    const auto Chunk=[](const char* Name, const std::string& Value) { return Be(Value.size(), 4)+Name+Value+Be(0, 4); }; // CRC is not checked
    const std::string Display=Be(33500, 2)+Be(16100, 2)+Be(13250, 2)+Be(34500, 2)+Be(7500, 2)+Be(3000, 2)+Be(15635, 2)+Be(16450, 2)+Be(10000000, 4)+Be(50, 4);
    const std::string ToneMap=Be(0xC0, 2)+Be(1017, 2)+Be(23045, 2)+Be(0x80, 1); // 203.4 cd/m2, headroom of 2.3045
    std::string GainMap(5, 0);
    for (size_t I=0; I<7; ++I) // Headrooms, minimum, maximum, gamma, offsets
        GainMap+=Be(I==1 || I==3?23:0, 4)+Be(10, 4);
    const std::string File=Be(0x89504E470D0A1A0A, 8)+Chunk("IHDR", Be(16, 4)+Be(9, 4)+Be(16, 1)+Be(2, 1)+Be(0, 3))
                          +Chunk("gAMA", Be(45455, 4))+Chunk("mDCV", Display)+Chunk("haTM", ToneMap)+Chunk("gmAP", GainMap)+Chunk("IDAT", std::string(8, 0))+Chunk("IEND", std::string());
    return std::vector<int8u>(File.begin(), File.end());
}

// Ambient viewing environment, orientation of a spherical video
std::vector<int8u> Mp4()
{
    const auto Atom=[](const char* Name, const std::string& Value) { return Be(8+Value.size(), 4)+Name+Value; };
    const std::string Ambient=Atom("amve", Be(3141234, 4)+Be(15000, 2)+Be(16000, 2));
    const std::string Spherical=Atom("sv3d", Atom("proj", Atom("prhd", Be(0, 4)+Be(0x000C8000, 4)+Be(0, 8))+Atom("equi", std::string(20, 0))));
    const std::string Entry=Atom("hvc1", std::string(7, 0)+Be(1, 1)+std::string(16, 0)+Be(16, 2)+Be(9, 2)+std::string(50, 0)+Ambient+Spherical);
    const std::string Track=Atom("trak", Atom("mdia", Atom("hdlr", std::string(8, 0)+"vide"+std::string(13, 0))+Atom("minf", Atom("stbl", Atom("stsd", Be(0, 4)+Be(1, 4)+Entry)))));
    const std::string File=Atom("ftyp", "isom"+Be(0, 4)+"isom")+Atom("moov", Track);
    return std::vector<int8u>(File.begin(), File.end());
}

// Audio definition model with decimal numbers
std::vector<int8u> Adm()
{
    const std::string Text="<audioFormatExtended version=\"ITU-R_BS.2076-2\"><audioChannelFormat audioChannelFormatID=\"AC_00031001\" audioChannelFormatName=\"Object\" typeLabel=\"0003\" typeDefinition=\"Objects\">"
                           "<audioBlockFormat audioBlockFormatID=\"AB_00031001_00000001\"><position coordinate=\"azimuth\">30.5</position><position coordinate=\"elevation\">0.5</position><gain>0.5</gain><diffuse>0.5</diffuse></audioBlockFormat>"
                           "</audioChannelFormat></audioFormatExtended>";
    return std::vector<int8u>(Text.begin(), Text.end());
}

// 1 presentation of 2 substreams in IAMF, without object
std::vector<int8u> Iamf()
{
    const auto Obu=[](unsigned Type, const std::string& Value) { return Be(Type<<3, 1)+Be(Value.size(), 1)+Value; };
    const std::string Gain=Be(0x80, 3)+Be(0, 2);
    const std::string File=Obu(0x1F, "iamf"+Be(0, 2))
                          +Obu(0x00, Be(0, 1)+"ipcm"+Be(0x8008, 2)+Be(0, 2)+Be(16, 2)+Be(48000, 4)) // Frames of 1024 samples of 16 bits
                          +Obu(0x01, Be(0x01000002, 4)+Be(0x00010020, 4)+Be(0x100200, 3)) // Channels
                          +Obu(0x02, Be(0x0101, 4)+Be(0x010000, 3)+Gain+Gain+Be(0x0180, 2)+Be(0, 5));
    return std::vector<int8u>(File.begin(), File.end());
}

void Open(MediaInfo& Info, const std::vector<int8u>& Bytes)
{
    Info.Open_Buffer_Init(Bytes.size());
    Info.Open_Buffer_Continue(&Bytes[0], Bytes.size());
    Info.Open_Buffer_Finalize();
}

// Fields without "/String"
std::map<Ztring, Ztring> RawFields(const std::vector<int8u>& Bytes)
{
    MediaInfo Info;
    Open(Info, Bytes);
    std::map<Ztring, Ztring> Fields;
    for (size_t Kind=0; Kind<Stream_Max; ++Kind)
        for (size_t Pos=0; Pos<Info.Count_Get((stream_t)Kind); ++Pos)
            for (size_t Field=0; Field<Info.Count_Get((stream_t)Kind, Pos); ++Field)
            {
                const Ztring Name=Info.Get((stream_t)Kind, Pos, Field, Info_Name);
                const Ztring Value=Info.Get((stream_t)Kind, Pos, Field);
                if (Name.find(__T("/String"))==Ztring::npos && !Value.empty())
                    Fields[Info.Get((stream_t)Kind, Pos, __T("StreamKind"))+__T(' ')+Name]=Value;
            }
    return Fields;
}

void RawFieldsPerLanguage(const std::string& Directory)
{
    static const char* Locales[]={"ar", "cs", "fr", "ja", "ru", "zh-CN"};
    const std::vector<int8u> Files[]={Wave(), Ttml(), Tiff(), Mxf(), Png(), Mp4(), Iamf()};
    for (size_t File=0; File<sizeof(Files)/sizeof(*Files); ++File)
    {
        Load(__T(""));
        const std::map<Ztring, Ztring> English=RawFields(Files[File]);
        Check("fields without /String", English.size()>30);
        for (size_t I=0; I<sizeof(Locales)/sizeof(*Locales); ++I)
        {
            Load(With(Catalog(Directory, Locales[I]), __T(" star.other;{count} LOCAL")));
            const std::map<Ztring, Ztring> Fields=RawFields(Files[File]);
            Check("same fields without /String whatever is the language", Fields.size()==English.size());
            for (std::map<Ztring, Ztring>::const_iterator Field=Fields.begin(); Field!=Fields.end(); ++Field)
            {
                const std::map<Ztring, Ztring>::const_iterator Expected=English.find(Field->first);
                Equal((std::string("field without /String in ")+Locales[I]+": "+Field->first.To_UTF8()).c_str(), Field->second, Expected==English.end()?Ztring():Expected->second);
            }
        }
    }
    Load(__T(""));
}

// Locales with another decimal separator or other letters in upper case, on Unix-like systems and on Windows
static const char* const SystemLocales[]={"fr_FR.UTF-8", "de_DE.UTF-8", "tr_TR.UTF-8", "French_France", "German_Germany", "Turkish_Turkey"};

void RawFieldsPerSystem()
{
    const std::vector<int8u> Files[]={Wave(), Ttml(), Tiff(), Mxf(), Png(), Mp4(), Adm()};
    for (size_t File=0; File<sizeof(Files)/sizeof(*Files); ++File)
    {
        const std::map<Ztring, Ztring> Expected=RawFields(Files[File]);
        for (size_t I=0; I<sizeof(SystemLocales)/sizeof(*SystemLocales); ++I)
        {
            if (!std::setlocale(LC_ALL, SystemLocales[I]))
                continue; // Not installed
            Check((std::string("same fields without /String with the system in ")+SystemLocales[I]).c_str(), RawFields(Files[File])==Expected);
            std::setlocale(LC_ALL, "C");
        }
    }
}

void Letters()
{
    // The locale of the system is not used, neither for accented letters nor for the "i" which is not the same in Turkish
    for (size_t I=0; I<=sizeof(SystemLocales)/sizeof(*SystemLocales); ++I)
    {
        if (I && !std::setlocale(LC_ALL, SystemLocales[I-1]))
            continue; // Not installed
        Equal("text in lower case", Utf8(Text_LowerCase("TITLE I \xC3\x89\xC4\x8C\xC5\xB8 \xCE\xA9 \xD0\x94\xD0\x81 \xE1\xBA\xBE")), Utf8("title i \xC3\xA9\xC4\x8D\xC3\xBF \xCF\x89 \xD0\xB4\xD1\x91 \xE1\xBA\xBF"));
        Equal("text in upper case", Utf8(Text_UpperCase("title i \xC3\xA9\xC4\x8D\xC3\xBF \xCF\x89 \xD0\xB4\xD1\x91 \xE1\xBA\xBF")), Utf8("TITLE I \xC3\x89\xC4\x8C\xC5\xB8 \xCE\xA9 \xD0\x94\xD0\x81 \xE1\xBA\xBE"));
        Equal("letters without another case", Utf8(Text_UpperCase("\xC3\x97\xC3\x9F\xC4\xB1\xC3\xB7")), Utf8("\xC3\x97\xC3\x9F\xC4\xB1\xC3\xB7"));
        std::setlocale(LC_ALL, "C");
    }
}

// Raw value the same whatever is the language and in JSON, its text in the language only in the text output
struct LocalizedField { stream_t Kind; const Char* Name; const Char* Raw; const Char* Text; };
template<size_t Size>
void LocalizedFields(const char* Format, const std::vector<int8u>& Bytes, const LocalizedField (&Fields)[Size])
{
    MediaInfo Info;
    Open(Info, Bytes);
    Info.Option(__T("Inform"), __T("JSON"));
    const Ztring Json=Info.Inform();
    Info.Option(__T("Inform"), __T(""));
    const Ztring Text=Info.Inform();
    for (size_t I=0; I<Size; ++I)
    {
        const Ztring Name=Fields[I].Name, Raw=Fields[I].Raw, InLanguage=Fields[I].Text;
        const Ztring JsonName=Name.substr(Name.rfind(__T(' '))+1); // Without the name of its group
        const std::string Label=Format+(" "+Name.To_UTF8());
        Equal((Label+" raw").c_str(), Info.Get(Fields[I].Kind, 0, Name), Raw);
        Equal((Label+" in the language").c_str(), Info.Get(Fields[I].Kind, 0, Name+__T("/String")), InLanguage);
        Check((Label+" raw in JSON").c_str(), Raw.empty() || Json.find(__T("\"")+JsonName+__T("\":\"")+Raw)!=Ztring::npos);
        Check((Label+" in the language not in JSON").c_str(), Json.find(JsonName+__T("_String"))==Ztring::npos);
        Check((Label+" in the language in the text output").c_str(), InLanguage.empty() || Text.find(__T(": ")+InLanguage)!=Ztring::npos);
    }
}

void ParameterList(const Ztring& Cs)
{
    // The list of the fields is in English and the language in use is not changed
    static const Char* const Options[]={__T("Info_Parameters"), __T("Info_Parameters_CSV")};
    for (size_t I=0; I<sizeof(Options)/sizeof(*Options); ++I)
    {
        Load(__T(""));
        const Ztring English=MediaInfo::Option_Static(Options[I]);
        Load(Cs);
        MediaInfo Info;
        Open(Info, Wave());
        const Ztring Text=Info.Inform();
        Equal("list of the fields in English", MediaInfo::Option_Static(Options[I]), English);
        Equal("same language after the list of the fields", Info.Inform(), Text);
        Info.Close();
        Open(Info, Wave());
        Equal("same language for the file opened after the list of the fields", Info.Inform(), Text);
    }
    Load(__T(""));
}

void Summaries(const Ztring& Cs)
{
    // The counts have their unit in the language in the summaries, they are numbers in the other outputs
    MediaInfo Info;
    Load(With(With(With(With(Cs, __T(" presentation.other;{count} P")), __T(" substream.other;{count} S")), __T(" conformance warning.other;{count} W")), __T("AdmProfile;A")));
    Open(Info, Iamf());
    Equal("raw count of presentations", Info.Get(Stream_Audio, 0, __T("NumberOfPresentations")), __T("1"));
    Equal("count of presentations in the language", Info.Get(Stream_Audio, 0, __T("NumberOfPresentations/String")), __T("1 P"));
    Equal("count of substreams in the language", Info.Get(Stream_Audio, 0, __T("NumberOfSubstreams/String")), __T("2 S"));
    Info.Option(__T("Inform"), __T("JSON"));
    Check("only raw counts in JSON", Info.Inform().find(__T("\"NumberOfPresentations\":\"1\",\"NumberOfSubstreams\":\"2\",\"NumberOfObjects\":\"0\"}"))!=Ztring::npos);
    Info.Option(__T("Inform"), __T(""));
    Check("only numbers in the text output", Info.Inform().find(__T(": 1 P"))==Ztring::npos);
    Info.Option(__T("Inform"), __T("Summary"));
    Check("counts in the summary of an audio stream", Info.Get(Stream_Audio, 0, __T("Inform")).find(__T(", 1 P, 2 S"))!=Ztring::npos);
    Info.Close();
    const std::string Adm="<audioFormatExtended version=\"ITU-R_BS.2076-2\"><profileList><profile profileName=\"P\" profileVersion=\"1\" profileLevel=\"1\">P</profile></profileList></audioFormatExtended>";
    Open(Info, std::vector<int8u>(Adm.begin(), Adm.end()));
    Check("ADM profile in the summary of an audio stream", Info.Get(Stream_Audio, 0, __T("Inform")).find(__T(" (A: P)"))!=Ztring::npos);
    Info.Close();
    Info.Option(__T("File_FileName"), __T("Image.wav"));
    Open(Info, Tiff());
    Equal("count of conformance warnings", Info.Get(Stream_General, 0, __T("ConformanceWarnings")), __T("1"));
    Check("count of conformance warnings in the summary of the file", Info.Get(Stream_General, 0, __T("Inform")).find(__T(" (1 W)"))!=Ztring::npos);
    Info.Close();
    Load(__T(""));
    Open(Info, Tiff());
    Check("count of conformance warnings in the English summary", Info.Get(Stream_General, 0, __T("Inform")).find(__T(" (1 conformance warning)"))!=Ztring::npos);
    Info.Option(__T("Inform"), __T(""));
}

void MediaIntegration(const Ztring& Cs)
{
    MediaInfo Info;
    Load(With(With(With(Cs, __T(" star.other;{count} LOCAL")), __T("Type_Cover_Back;LOCAL (back)")), __T("Genre_017;LOCAL genre")));
    Open(Info, Wave());
    Check("WAV has one audio stream (not 22 streams)", Info.Count_Get(Stream_Audio)==1);
    Equal("WAV raw channel count", Info.Get(Stream_Audio, 0, __T("Channel(s)")), __T("22"));
    Equal("WAV production formatted channels", Info.Get(Stream_Audio, 0, __T("Channel(s)/String")), __T("22 kan\u00E1l\u016F"));
    Equal("WAV raw decimal value", Info.Get(Stream_Audio, 0, __T("LoudnessValue")), __T("-23.50"));
    Equal("WAV decimal value in the text output", Info.Get(Stream_Audio, 0, __T("LoudnessValue/String")), __T("-23,50"));
    Equal("WAV raw rating", Info.Get(Stream_General, 0, __T("Rating")), __T("4 stars (196/255, Player)"));
    Equal("WAV rating in the text output", Info.Get(Stream_General, 0, __T("Rating/String")), __T("4 LOCAL (196/255, Player)"));
    Equal("WAV raw cover type", Info.Get(Stream_General, 0, __T("Cover_Type")), __T("Cover (back)"));
    Equal("WAV cover type in the text output", Info.Get(Stream_General, 0, __T("Cover_Type/String")), __T("LOCAL (back)"));
    Equal("WAV raw genre", Info.Get(Stream_General, 0, __T("Genre")), __T("Rock"));
    Equal("WAV genre in the text output", Info.Get(Stream_General, 0, __T("Genre/String")), __T("LOCAL genre"));
    Info.Option(__T("Inform"), __T("JSON"));
    const Ztring JsonCs=Info.Inform();
    Check("JSON raw numeric channel field", JsonCs.find(__T("\"Channels\":\"22\""))!=Ztring::npos);
    Check("JSON raw decimal field", JsonCs.find(__T("\"LoudnessValue\":\"-23.50\""))!=Ztring::npos);
    Info.Option(__T("Inform"), __T("XML"));
    const Ztring XmlCs=Info.Inform();
    Check("XML raw numeric channel field", XmlCs.find(__T("<Channels>22</Channels>"))!=Ztring::npos);
    Load(__T(""));
    Info.Option(__T("Inform"), __T("JSON"));
    Equal("JSON is unchanged by language switch", Info.Inform(), JsonCs);
    Info.Option(__T("Inform"), __T("XML"));
    Equal("XML is unchanged by language switch", Info.Inform(), XmlCs);
    Info.Close();
    Load(With(Cs, __T("Language_fr;LOCAL (fr)")));
    Open(Info, Ttml());
    Equal("TTML raw list of languages", Info.Get(Stream_General, 0, __T("Text_Language_List")), __T("French (CA)"));
    Equal("TTML list of languages in the language", Info.Get(Stream_General, 0, __T("Text_Language_List/String")), __T("LOCAL (fr) (CA)"));
    Info.Close();
    Load(Cs);
    static const LocalizedField Settings[]={
        {Stream_General, __T("ShutterSpeed_Time"), __T("1.500"), __T("1,5 s")},
        {Stream_General, __T("IrisFNumber"), __T("2.8"), __T("2,8")},
        {Stream_General, __T("ExposureBiasValue"), __T("-0.33"), __T("-0,33")},
        {Stream_General, __T("LensZoomActualFocalLength"), __T("60.5"), __T("60,5 mm")},
        {Stream_Image, __T("Density_X"), __T("72.500"), __T("")},
        {Stream_Image, __T("Density"), __T(""), __T("72,500 dpi")}
    };
    LocalizedFields("TIFF", Tiff(), Settings);
    static const LocalizedField Camera[]={
        {Stream_Other, __T("CaptureFrameRate_FirstFrame"), __T("23.976"), __T("23,976 FPS")},
        {Stream_Other, __T("ShutterSpeed_Time_FirstFrame"), __T("1/50"), __T("1/50 s")},
        {Stream_Other, __T("CameraMasterGainAdjustment_FirstFrame"), __T("12.50"), __T("12,50 dB")},
        {Stream_Other, __T("CameraKneePoint_FirstFrame"), __T("90.5"), __T("90,5%")},
        {Stream_Other, __T("CameraKneeSlope_FirstFrame"), __T("1.250"), __T("1,250")},
        {Stream_Other, __T("CameraAttributes_FirstFrame"), __T("Camera 1.10"), __T("")}
    };
    LocalizedFields("MXF", Mxf(), Camera);
    static const LocalizedField Hdr[]={
        {Stream_Image, __T("Gamma"), __T("0.455"), __T("0,455")},
        {Stream_Image, __T("MasteringDisplay_ColorPrimaries"), __T("R: x=0.670000 y=0.322000, G: x=0.265000 y=0.690000, B: x=0.150000 y=0.060000, White point: x=0.312700 y=0.329000"), __T("R: x=0,670000 y=0,322000, G: x=0,265000 y=0,690000, B: x=0,150000 y=0,060000, White point: x=0,312700 y=0,329000")},
        {Stream_Image, __T("MasteringDisplay_Luminance"), __T("min: 0.0050 cd/m2, max: 1000 cd/m2"), __T("min: 0,0050 cd/m2, max: 1000 cd/m2")},
        {Stream_Image, __T("HdrReferenceWhite"), __T("203.4 cd/m2"), __T("203,4 cd/m2")},
        {Stream_Image, __T("HeadroomAdaptiveToneMap BaselineHdrHeadroom"), __T("2.3045"), __T("2,3045")},
        {Stream_Image, __T("HeadroomAdaptiveToneMap ReferenceWhiteToneMapping"), __T("Yes"), __T("")},
        {Stream_Image, __T("GainMap_Max"), __T("2.3"), __T("2,3")}
    };
    LocalizedFields("PNG", Png(), Hdr);
    static const LocalizedField Ambient[]={
        {Stream_Video, __T("AmbientViewingEnvironment_Illuminance"), __T("314.123"), __T("314,1234 lux")},
        {Stream_Video, __T("AmbientViewingEnvironment_Chromaticity"), __T("x=0.30000, y=0.32000"), __T("x=0,30000, y=0,32000")},
        {Stream_Video, __T("Spatial ProjectionType"), __T("Equirectangular"), __T("")},
        {Stream_Video, __T("Spatial PoseYaw"), __T("12.500"), __T("12,500")}
    };
    LocalizedFields("MP4", Mp4(), Ambient);
    Load(__T(""));
}
}

int main(int Argc, char** Argv)
{
    if (Argc!=2)
    {
        std::cerr << "Usage: count_localization <MediaInfo CSV catalog directory>\n";
        return 2;
    }
    MediaInfo::Option_Static(__T("Info_Version"));
    Equal("public formatter capability", MediaInfo::Option_Static(__T("Language_Format")), __T("1"));
    const Ztring Cs=Catalog(Argv[1], "cs");
    Czech(Cs);
    Selector(Argv[1]);
    RuleExpressions();
    CatalogRules();
    InvariantUnits();
    Fractions();
    DecimalTexts();
    EnglishTexts();
    ShippedCatalogs(Argv[1]);
    EnglishTable(Argv[1]);
    OtherLanguages(Argv[1]);
    DecimalForms(Argv[1]);
    FallbackAndArguments(Cs);
    RawFieldsPerLanguage(Argv[1]);
    RawFieldsPerSystem();
    Letters();
    ParameterList(Cs);
    Summaries(Cs);
    MediaIntegration(Cs);
    std::cout << (Failures ? "FAIL: " : "PASS: ") << Checks << " assertions, " << Failures << " failures\n";
    return Failures ? 1 : 0;
}
