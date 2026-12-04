#include "core.h"
#include <windows.h>
#include "sqlite3.h"
#include <fstream>
#include <stdexcept>
#include <algorithm>
#include <memory>
#include <cctype>
#include <cwctype>

namespace fw {
std::wstring Wide(const std::string& s){
 if(s.empty())return {};
 int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
 if(!n)throw std::runtime_error("文件必须使用 UTF-8 编码");
 std::wstring out(n,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n);return out;
}
std::string Utf8(const std::wstring& s){
 if(s.empty())return {};
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
 if(!n)throw std::runtime_error("无效的 Unicode 文本");
 std::string out(n,0);WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n,nullptr,nullptr);return out;
}
static bool boundary(wchar_t c){
 return iswspace(c)||(c<128&&ispunct(static_cast<unsigned char>(c)))||(c>=0x2000&&c<=0x206f)||(c>=0x3000&&c<=0x303f)||
  c==0xff08||c==0xff09||c==0xff0c||c==0xff01||c==0xff1f||c==0x00A0||c==0x00AB||c==0x00BB||
  c==0xFF1A||c==0xFF1B||c==0xFF3B||c==0xFF3D||c==0xFF5B||c==0xFF5D;
}
std::optional<std::string> Normalize(const std::wstring& text){
 if(text.size()>512)return {};
 // 预处理：移除隐形格式字符、展开连字、处理 PDF 跨行断字
 std::wstring preprocessed;
 for(size_t i=0;i<text.size();++i){
  wchar_t c=text[i];
  // 忽略零宽和软连字符
  if(c==0x00AD||c==0x200B||c==0x200C||c==0x200D||c==0x2060||c==0xFEFF)continue;
  // 展开拉丁连字
  if(c==0xFB00){preprocessed+=L"ff";continue;}
  if(c==0xFB01){preprocessed+=L"fi";continue;}
  if(c==0xFB02){preprocessed+=L"fl";continue;}
  if(c==0xFB03){preprocessed+=L"ffi";continue;}
  if(c==0xFB04){preprocessed+=L"ffl";continue;}
  // PDF 跨行断字：<字母><连字符><换行><可选空白><字母> -> <字母><连字符><字母>
  if((c==L'-'||c==0x2010||c==0x2011)&&i>0&&i+1<text.size()){
   wchar_t prev=preprocessed.empty()?L'\0':preprocessed.back();
   if((prev>=L'a'&&prev<=L'z')||(prev>=L'A'&&prev<=L'Z')){
    size_t j=i+1;
    // 跳过连字符后的 \r \n 及行首空白
    while(j<text.size()&&(text[j]==L'\r'||text[j]==L'\n'))++j;
    while(j<text.size()&&(text[j]==L' '||text[j]==L'\t'))++j;
    if(j<text.size()){
     wchar_t next=text[j];
     if((next>=L'a'&&next<=L'z')||(next>=L'A'&&next<=L'Z')){
      // 确认是跨行断字，折叠为单个连字符
      preprocessed+=L'-';
      i=j-1;  // 循环会 ++i，所以这里 j-1
      continue;
     }
    }
   }
  }
  preprocessed+=c;
 }
 size_t a=0,b=preprocessed.size();
 while(a<b&&boundary(preprocessed[a]))++a;
 while(b>a&&boundary(preprocessed[b-1]))--b;
 if(a==b||b-a>128)return {};
 std::string out;bool letterBefore=false;
 for(size_t i=a;i<b;++i){
  wchar_t c=preprocessed[i];
  if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
  // 统一排版引号和连字符
  if(c==0x2018||c==0x2019||c==0x02BC)c=L'\'';
  if(c==0x2010||c==0x2011)c=L'-';
  if(c>=L'a'&&c<=L'z'){out.push_back(static_cast<char>(c));letterBefore=true;}
  else if((c==L'-'||c==L'\'')&&letterBefore&&i+1<b){out.push_back(c==L'-'?'-':'\'');letterBefore=false;}
  else return {};
 }
 return out;
}
bool CsvReader::next(std::vector<std::string>& row){
 row.clear();std::string field;bool quoted=false,closed=false,started=false;size_t bytes=0;
 auto emit=[&]{if(row.size()>=256)throw std::runtime_error("CSV 列数过多");row.push_back(field);field.clear();closed=false;};
 for(;;){int v=input.get();if(v==EOF){if(input.bad())throw std::runtime_error("读取词库失败");if(quoted)throw std::runtime_error("CSV 引号未闭合");if(!started)return false;emit();return true;}
  started=true;char c=static_cast<char>(v);if(++bytes>4*1024*1024||field.size()>1024*1024)throw std::runtime_error("CSV 单行或字段过大");if(!c)throw std::runtime_error("CSV 包含空字符");
  if(quoted){if(c=='"'){if(input.peek()=='"'){input.get();++bytes;field+='"';}else{quoted=false;closed=true;}}else field+=c;continue;}
  if(c==','){emit();continue;}
  if(c=='\n'||c=='\r'){if(c=='\r'&&input.peek()=='\n')input.get();emit();return true;}
  if(closed)throw std::runtime_error("CSV 结束引号后有非法字符");
  if(c=='"'){if(!field.empty())throw std::runtime_error("CSV 非法引号");quoted=true;}else field+=c;
 }
}
namespace {
struct Db {sqlite3* p=nullptr;~Db(){if(p)sqlite3_close(p);}void open(const std::filesystem::path& path,int flags){auto name=Utf8(path.wstring());if(sqlite3_open_v2(name.c_str(),&p,flags,nullptr)!=SQLITE_OK)throw std::runtime_error("打开词库索引失败");sqlite3_busy_timeout(p,300);}};
struct Stmt {sqlite3_stmt* p=nullptr;~Stmt(){if(p)sqlite3_finalize(p);}Stmt(sqlite3* db,const char* sql){if(sqlite3_prepare_v2(db,sql,-1,&p,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));}};
void exec(sqlite3* db,const char* sql){if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));}
std::string column(sqlite3_stmt* s,int i){const auto* t=sqlite3_column_text(s,i);return t?reinterpret_cast<const char*>(t):"";}
void bindText(sqlite3_stmt* s,int i,const std::string& value){if(sqlite3_bind_text(s,i,value.c_str(),static_cast<int>(value.size()),SQLITE_TRANSIENT)!=SQLITE_OK)throw std::runtime_error("索引字段绑定失败");}
std::string newlines(std::string s){size_t at=0;while((at=s.find("\\n",at))!=std::string::npos){s.replace(at,2,"\n");++at;}return s;}
}
ImportStats Dictionary::Import(const std::filesystem::path& csv,const std::filesystem::path& database,const std::function<void(int)>& progress){
 std::ifstream in(csv,std::ios::binary);if(!in)throw std::runtime_error("无法打开词库文件");
 const auto totalBytes=std::filesystem::file_size(csv);size_t processed=0;int lastPercent=0;
 if(progress)progress(0);
 auto temp=database;temp+=L".import";ImportStats stats;
 try{
  std::error_code ec;std::filesystem::remove(temp,ec);
  {
   Db db;db.open(temp,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE);
   exec(db.p,"PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF; PRAGMA cache_size=-2048; CREATE TABLE entries(word TEXT PRIMARY KEY,phonetic TEXT NOT NULL,pos TEXT NOT NULL,translation TEXT NOT NULL) WITHOUT ROWID; BEGIN;");
   CsvReader reader(in);std::vector<std::string> header,row;if(!reader.next(header))throw std::runtime_error("词库文件为空");
   if(header[0].compare(0,3,"\xef\xbb\xbf")==0)header[0].erase(0,3);
   auto index=[&](const char* s){auto it=std::find(header.begin(),header.end(),s);return it==header.end()?-1:static_cast<int>(it-header.begin());};
   int w=index("word"),t=index("translation"),p=index("phonetic"),pos=index("pos");if(w<0||t<0)throw std::runtime_error("缺少 word 或 translation 列");
   Stmt insert(db.p,"INSERT INTO entries VALUES(?1,?2,?3,?4) ON CONFLICT(word) DO UPDATE SET translation=CASE WHEN translation=excluded.translation THEN translation ELSE translation||char(10)||excluded.translation END,phonetic=CASE WHEN phonetic='' THEN excluded.phonetic ELSE phonetic END,pos=CASE WHEN pos='' THEN excluded.pos ELSE pos END;");
   while(reader.next(row)){
    if(progress&&++processed%4096==0&&totalBytes){auto offset=in.tellg();if(offset>=0){int percent=static_cast<int>(std::min<uintmax_t>(99,static_cast<uintmax_t>(offset)*100/totalBytes));if(percent>lastPercent){progress(percent);lastPercent=percent;}}}
    if(row.size()!=header.size()){++stats.skipped;continue;}
    for(auto& f:row)Wide(f);
    auto word=Normalize(Wide(row[w]));if(!word||row[t].empty()||row[t].size()>65536){++stats.skipped;continue;}
    std::string phon=p>=0?row[p]:"",part=pos>=0?row[pos]:"";if(phon.size()>2048||part.size()>2048){++stats.skipped;continue;}
    bindText(insert.p,1,*word);bindText(insert.p,2,phon);bindText(insert.p,3,part);bindText(insert.p,4,newlines(row[t]));
    if(sqlite3_step(insert.p)!=SQLITE_DONE)throw std::runtime_error(sqlite3_errmsg(db.p));sqlite3_reset(insert.p);sqlite3_clear_bindings(insert.p);++stats.accepted;
   }
   if(!stats.accepted)throw std::runtime_error("没有可导入的英文单词和中文释义");
   exec(db.p,"COMMIT;");Stmt count(db.p,"SELECT count(*) FROM entries");if(sqlite3_step(count.p)!=SQLITE_ROW)throw std::runtime_error("统计词条失败");stats.entries=static_cast<size_t>(sqlite3_column_int64(count.p,0));stats.duplicates=stats.accepted-stats.entries;
  }
  if(!MoveFileExW(temp.c_str(),database.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("替换词库失败，旧词库已保留");
  if(progress)progress(100);
  return stats;
 }catch(...){std::error_code ec;std::filesystem::remove(temp,ec);throw;}
}
std::optional<Entry> Dictionary::Lookup(const std::filesystem::path& database,const std::string& word){
 if(!std::filesystem::exists(database))return {};
 Db db;db.open(database,SQLITE_OPEN_READONLY);
 Stmt q(db.p,"SELECT word,phonetic,pos,translation FROM entries WHERE word=?1");

 // 第一步：精确查询
 bindText(q.p,1,word);
 int result=sqlite3_step(q.p);
 if(result==SQLITE_ROW)return Entry{column(q.p,0),column(q.p,1),column(q.p,2),column(q.p,3)};
 if(result!=SQLITE_DONE)throw std::runtime_error("词库查询失败");

 // 第二步：生成词形还原候选列表
 std::vector<std::string> candidates;
 auto addCandidate=[&](const std::string& c){
  if(!c.empty()&&c!=word&&std::find(candidates.begin(),candidates.end(),c)==candidates.end())candidates.push_back(c);
 };

 size_t len=word.size();
 // 所有格：remove 's
 if(len>3&&word.substr(len-2)=="'s"){
  std::string stem=word.substr(0,len-2);
  addCandidate(stem);
  // 对词干继续尝试复数还原
  size_t sl=stem.size();
  if(sl>4&&stem.substr(sl-3)=="ies")addCandidate(stem.substr(0,sl-3)+"y");
  if(sl>3&&stem.back()=='s'&&stem[sl-2]!='s')addCandidate(stem.substr(0,sl-1));
 }

 // 连字符断词合并（PDF 跨行）
 auto pos=word.find('-');
 if(pos!=std::string::npos&&pos==word.rfind('-'))addCandidate(word.substr(0,pos)+word.substr(pos+1));

 // 复数还原
 if(len>4&&word.substr(len-3)=="ies")addCandidate(word.substr(0,len-3)+"y");
 if(len>4&&word.substr(len-3)=="ves"){
  addCandidate(word.substr(0,len-3)+"f");
  addCandidate(word.substr(0,len-3)+"fe");
 }
 if(len>5){
  if(word.substr(len-4)=="ches"||word.substr(len-4)=="shes"||word.substr(len-4)=="sses")addCandidate(word.substr(0,len-2));
 }
 if(len>4&&(word.substr(len-3)=="xes"||word.substr(len-3)=="zes"||word.substr(len-3)=="ses"||word.substr(len-3)=="oes"))addCandidate(word.substr(0,len-2));
 if(len>3&&word.back()=='s'&&word[len-2]!='s'&&word[len-2]!='u'&&word[len-2]!='i')addCandidate(word.substr(0,len-1));

 // 过去式 -ed
 if(len>4&&word.substr(len-3)=="ied")addCandidate(word.substr(0,len-3)+"y");
 if(len>4&&word.substr(len-2)=="ed"){
  addCandidate(word.substr(0,len-2));  // walk+ed
  addCandidate(word.substr(0,len-1));  // bake+d
  // 双写辅音：stopped -> stop
  if(len>5&&word[len-3]==word[len-4]&&std::string("bcdfghjklmnpqrstvwxz").find(word[len-3])!=std::string::npos){
   addCandidate(word.substr(0,len-3));
  }
 }

 // 现在分词 -ing
 if(len>5&&word.substr(len-4)=="ying")addCandidate(word.substr(0,len-4)+"ie");
 if(len>5&&word.substr(len-3)=="ing"){
  addCandidate(word.substr(0,len-3));  // walk+ing
  addCandidate(word.substr(0,len-3)+"e");  // bake -> baking
  // 双写辅音：running -> run
  if(len>6&&word[len-4]==word[len-5]&&std::string("bcdfghjklmnpqrstvwxz").find(word[len-4])!=std::string::npos){
   addCandidate(word.substr(0,len-4));
  }
 }

 // 比较级/最高级
 if(len>4&&word.substr(len-3)=="ier")addCandidate(word.substr(0,len-3)+"y");
 if(len>5&&word.substr(len-4)=="iest")addCandidate(word.substr(0,len-4)+"y");
 if(len>4&&word.substr(len-2)=="er"){
  addCandidate(word.substr(0,len-2));
  addCandidate(word.substr(0,len-1));  // -r
  if(len>5&&word[len-3]==word[len-4]&&std::string("bcdfghjklmnpqrstvwxz").find(word[len-3])!=std::string::npos){
   addCandidate(word.substr(0,len-3));
  }
 }
 if(len>5&&word.substr(len-3)=="est"){
  addCandidate(word.substr(0,len-3));
  addCandidate(word.substr(0,len-2));  // -st
  if(len>6&&word[len-4]==word[len-5]&&std::string("bcdfghjklmnpqrstvwxz").find(word[len-4])!=std::string::npos){
   addCandidate(word.substr(0,len-4));
  }
 }

 // 副词 -ly
 if(len>4&&word.substr(len-3)=="ily")addCandidate(word.substr(0,len-3)+"y");
 if(len>4&&word.substr(len-2)=="ly")addCandidate(word.substr(0,len-2));

 // 依次查询候选
 for(const auto& candidate:candidates){
  sqlite3_reset(q.p);
  sqlite3_clear_bindings(q.p);
  bindText(q.p,1,candidate);
  result=sqlite3_step(q.p);
  if(result==SQLITE_ROW)return Entry{column(q.p,0),column(q.p,1),column(q.p,2),column(q.p,3)};
  if(result!=SQLITE_DONE)throw std::runtime_error("词库查询失败");
 }

 return {};
}
size_t Dictionary::Count(const std::filesystem::path& database){if(!std::filesystem::exists(database))return 0;Db db;db.open(database,SQLITE_OPEN_READONLY);Stmt q(db.p,"SELECT count(*) FROM entries");if(sqlite3_step(q.p)!=SQLITE_ROW)throw std::runtime_error("词库统计失败");return static_cast<size_t>(sqlite3_column_int64(q.p,0));}
}
