#include "core.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <functional>
int failures=0,checks=0;
void check(bool ok,const char* label){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<label<<"\n";}}
bool throws(const std::function<void()>& f){try{f();return false;}catch(...){return true;}}
int main(){
 using namespace fw;
 check(Normalize(L"  “HELLO!” ")==std::optional<std::string>("hello"),"normalize case and boundary punctuation");
 check(Normalize(L"don't")==std::optional<std::string>("don't"),"apostrophe");
 check(Normalize(L"well-known")==std::optional<std::string>("well-known"),"hyphen");
 // PDF 连字展开
 check(Normalize(L"ﬁle")==std::optional<std::string>("file"),"ligature fi");
 check(Normalize(L"ﬂoor")==std::optional<std::string>("floor"),"ligature fl");
 check(Normalize(L"oﬀer")==std::optional<std::string>("offer"),"ligature ff");
 check(Normalize(L"aﬃx")==std::optional<std::string>("affix"),"ligature ffi");
 check(Normalize(L"baﬄe")==std::optional<std::string>("baffle"),"ligature ffl");
 // 零宽字符与软连字符
 check(Normalize(L"hel​lo")==std::optional<std::string>("hello"),"zero-width space");
 check(Normalize(L"test­ing")==std::optional<std::string>("testing"),"soft hyphen");
 check(Normalize(L"w‌ord﻿")==std::optional<std::string>("word"),"mixed invisible chars");
 // PDF 跨行断字（连字符 + 换行 + 字母）
 check(Normalize(L"inter-\r\nnational")==std::optional<std::string>("inter-national"),"PDF hyphen line break CRLF");
 check(Normalize(L"trans-\nlation")==std::optional<std::string>("trans-lation"),"PDF hyphen line break LF");
 check(Normalize(L"well-\r\n  known")==std::optional<std::string>("well-known"),"PDF hyphen line break with leading spaces");
 check(Normalize(L"cross‐\nreference")==std::optional<std::string>("cross-reference"),"PDF Unicode hyphen U+2010");
 check(Normalize(L"non‑\r\nbreaking")==std::optional<std::string>("non-breaking"),"PDF Unicode non-breaking hyphen U+2011");
 // 排版引号和连字符归一化
 check(Normalize(L"can’t")==std::optional<std::string>("can't"),"right single quotation mark");
 check(Normalize(L"‘word’")==std::optional<std::string>("word"),"quotation marks as boundaries");
 check(Normalize(L"coʼoperate")==std::optional<std::string>("co'operate"),"modifier letter apostrophe");
 // 全角标点
 check(Normalize(L"［word］")==std::optional<std::string>("word"),"full-width brackets");
 check(Normalize(L"word test")==std::optional<std::string>(),"non-breaking space between words rejects");
 // 保持现有全部拒绝测试
 for(auto bad:{L"",L"two words",L"foo\nbar",L"abc123",L"foo_bar",L"x--y",L"中文",L"a/b",L"<b>word</b>"})check(!Normalize(bad),"reject invalid word");
 check(!Normalize(std::wstring(129,L'a')),"reject long input");
 check(Wide(Utf8(L"中文 /həˈləʊ/"))==L"中文 /həˈləʊ/","utf8 round trip");
 std::istringstream input("word,translation\r\nhello,\"a,b\nquote \"\"yes\"\"\"\r\nend,last");
 CsvReader reader(input); std::vector<std::string> row;
 check(reader.next(row)&&row==std::vector<std::string>({"word","translation"}),"csv header");
 check(reader.next(row)&&row==std::vector<std::string>({"hello","a,b\nquote \"yes\""}),"csv quoted multiline and escapes");
 check(reader.next(row)&&row.size()==2&&row[1]=="last"&&!reader.next(row),"csv final row");
 std::istringstream broken("a,\"unterminated");CsvReader brokenReader(broken);
 check(throws([&]{brokenReader.next(row);}),"reject broken quote");
 auto dir=std::filesystem::path("build/test-data");std::filesystem::create_directories(dir);
 auto csv=dir/"test.csv", db=dir/"dictionary.db";
 {std::ofstream out(csv,std::ios::binary);out<<"\xEF\xBB\xBFword,translation,phonetic,pos,extra\nHELLO,你好,həˈləʊ,int.,ignored\nhello,问候,,,\ntwo words,短语,,,\nempty,,,,\nretry,重试,,,\ntranslation,翻译,,,\ninternational,国际的,,,\nunit,单位,,,\nstop,停止,,,\nconfigure,配置,,,\nuser,用户,,,\n";}
 try{std::vector<int> progress;auto stats=Dictionary::Import(csv,db,[&](int p){progress.push_back(p);});check(stats.entries==8&&stats.accepted==9&&stats.duplicates==1&&stats.skipped==2,"import counters");
 check(progress.size()>=2&&progress.front()==0&&progress.back()==100,"import progress starts at zero and completes after replacement");
 auto e=Dictionary::Lookup(db,"hello");check(e&&e->translation=="你好\n问候"&&e->phonetic=="həˈləʊ"&&e->pos=="int.","merge entries and preserve optional metadata");
 // 词形还原测试
 auto retries=Dictionary::Lookup(db,"retries");check(retries&&retries->word=="retry","lemmatization: -ies -> -y");
 auto translations=Dictionary::Lookup(db,"translations");check(translations&&translations->word=="translation","lemmatization: plural -s");
 auto hyphenMerge=Dictionary::Lookup(db,"inter-national");check(hyphenMerge&&hyphenMerge->word=="international","lemmatization: hyphen merge");
 auto units=Dictionary::Lookup(db,"units");check(units&&units->word=="unit","lemmatization: units -> unit");
 auto stopped=Dictionary::Lookup(db,"stopped");check(stopped&&stopped->word=="stop","lemmatization: stopped -> stop (double consonant)");
 auto configuring=Dictionary::Lookup(db,"configuring");check(configuring&&configuring->word=="configure","lemmatization: configuring -> configure");
 auto userPossessive=Dictionary::Lookup(db,"user's");check(userPossessive&&userPossessive->word=="user","lemmatization: user's -> user (possessive)");
 check(!Dictionary::Lookup(db,"missing"),"missing word");check(Dictionary::Count(db)==8,"database count");
 {std::ofstream out(csv);out<<"word,translation\nhello,\"broken";}
 std::vector<int> failedProgress;
 check(throws([&]{Dictionary::Import(csv,db,[&](int p){failedProgress.push_back(p);});}),"bad import fails");
 check(std::find(failedProgress.begin(),failedProgress.end(),100)==failedProgress.end(),"failed import does not report completed");
 check(Dictionary::Lookup(db,"hello").has_value(),"bad import preserves old database");
 }catch(const std::exception& e){check(false,e.what());}
 check(!Dictionary::Lookup(dir/"absent.db","hello"),"missing database no creation");
 std::cout<<checks-failures<<"/"<<checks<<" PASS\n";return failures?1:0;
}
