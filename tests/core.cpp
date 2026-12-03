#include <smartflow/Flow.h>
#include <stdexcept>
using namespace smartflow;
static void check(bool b){if(!b)throw std::runtime_error("Core invariant failed");}
int main(){
    Registry r;auto descriptor=ref("count");descriptor["output"]=Object{{"port","n"},{"schema","number"}};
    auto alg=ref("add");int count=0;r.add({descriptor,{{alg,[&](const Invocation& c){++count;c.publish(2);return 3;}}}});
    auto node=Object{{"id","first"},{"contract",ref("count")},{"algorithm",alg},{"params",Object{}}};
    Object graph{{"schemaVersion",1},{"id","test"},{"nodes",Array{node}},{"edges",Array{}}};
    check(validate(graph,r).isEmpty());auto w=workspaceFor(graph);check(readWorkspace(w)==w);
    Cache cache;std::atomic_bool stop{false};int previews=0;
    auto run=execute(graph,r,{},stop,[&](Object snap){if(snap["nodes"].toObject()["first"].toObject().contains("preview"))++previews;},&cache);
    check(previews==1&&run["outputs"].toObject()["first"]==3);
    check(execute(graph,r,{},stop,{},&cache)["nodes"].toObject()["first"].toObject()["status"]=="reused"&&count==1);
    node["contract"]=ref("missing");graph["nodes"]=Array{node};
    check(!validate(graph,r).isEmpty());check(execute(graph,r,{},stop)["phase"]=="failed");
}

