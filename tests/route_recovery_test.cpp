// SPDX-License-Identifier: GPL-3.0-only
// Exercise callback bookkeeping without connecting to PipeWire.
#define main v4wd_application_main
#include "../src/daemon/main.cpp"
#undef main
#include <iostream>
#include <stdexcept>

void check(bool pass,const char *why){if(!pass)throw std::runtime_error(why);}
int main(int argc,char **argv){
    if(std::filesystem::path(argv[0]).filename()=="pw-link") {
        const char *path=std::getenv("V4W_TEST_GRAPH");if(!path)return 2;
        if(argc==2&&std::string(argv[1])=="-l") {std::ifstream file(path);std::cout<<file.rdbuf();return file.bad()?1:0;}
        if(argc==3){std::ofstream file(path,std::ios::app);file<<argv[1]<<"\n  |-> "<<argv[2]<<'\n';return file?0:1;}
        return 2;
    }
    try{
    Demo d;
    pw_node_info anonymous{};anonymous.id=34;
    on_node_info(&d,&anonymous);
    check(d.target_node_id==SPA_ID_INVALID,"empty target selected anonymous node");
    d.target_name="headphones";
    spa_dict_item entries[]={{PW_KEY_NODE_NAME,"headphones"},{PW_KEY_NODE_DESCRIPTION,"USB Headphones"},
                             {PW_KEY_MEDIA_CLASS,"Audio/Sink"},{PW_KEY_OBJECT_SERIAL,"76"}};
    spa_dict props=SPA_DICT_INIT(entries,4);
    pw_node_info node{};node.id=71;node.props=&props;
    on_node_info(&d,&node);
    node.props=nullptr;on_node_info(&d,&node);
    check(d.nodes.at(71).name=="headphones"&&d.nodes.at(71).serial==76,"state event erased node identity");
    spa_dict_item partialEntries[]={{PW_KEY_NODE_DESCRIPTION,"Updated name"}};
    spa_dict partial=SPA_DICT_INIT(partialEntries,1);node.props=&partial;on_node_info(&d,&node);
    check(d.nodes.at(71).name=="headphones"&&d.nodes.at(71).media_class=="Audio/Sink"&&d.nodes.at(71).serial==76,"partial node props erased other keys");
    spa_dict_item portEntries[]={{PW_KEY_NODE_ID,"71"},{PW_KEY_AUDIO_CHANNEL,"FR"},{PW_KEY_PORT_NAME,"playback_FR"}};
    spa_dict portProps=SPA_DICT_INIT(portEntries,3);pw_port_info port{};port.id=82;port.direction=PW_DIRECTION_INPUT;port.props=&portProps;
    on_port_info(&d,&port);port.props=nullptr;on_port_info(&d,&port);
    check(d.ports.at(82).node_id==71&&d.ports.at(82).channel=="FR"&&d.ports.at(82).name=="playback_FR","incremental port event erased identity");
    const std::string listing="v4w_filter:output_FL\n  |-> headphones:playback_FL\nother:out\n  |-> headphones:playback_FR\n";
    using Pair=std::pair<std::string,std::string>;
    const std::vector<Pair> stereo{{"v4w_filter:output_FL","headphones:playback_FL"},{"v4w_filter:output_FR","headphones:playback_FR"}};
    auto missing=v4w::routing::missing_links(listing,stereo);
    check(missing.size()==1&&missing.front()==stereo[1],"left channel incorrectly verified entire stereo pair");
    check(v4w::routing::missing_links("",stereo).size()==2,"cold boot never-connected pair not retried");
    check(v4w::routing::has_link("headphones:playback_FR\n  |<- v4w_filter:output_FR\n",stereo[1].first,stereo[1].second),"reverse listing not detected");
    check(!v4w::routing::has_link(listing,"other","headphones:playback_FR"),"substring endpoint incorrectly adopted");
    check(v4w::routing::shell_quote("a'b")=="'a'\\''b'","endpoint shell quoting");
    // Stale metadata naming an unplugged device must not become the target.
    d.nodes.clear();d.target_name.clear();d.target_node_id=SPA_ID_INVALID;
    d.desired_target.clear();d.sink_node_id=34;d.filter_node_id=36;
    d.stream_route=true;d.takeover=false;d.metadata=nullptr;
    retarget(&d,"alsa_output.test-sink");
    check(d.target_name.empty(),"vanished device adopted as output target");
    check(d.desired_target=="alsa_output.test-sink","waiting device not remembered");
    spa_dict_item analogItems[]={{PW_KEY_NODE_NAME,"alsa_output.analog"},
                                 {PW_KEY_MEDIA_CLASS,"Audio/Sink"}};
    spa_dict analogProps=SPA_DICT_INIT(analogItems,2);
    pw_node_info analog{};analog.id=69;analog.props=&analogProps;
    on_node_info(&d,&analog);
    check(fallback_sink(&d)=="alsa_output.analog","fallback did not prefer present sink");
    spa_dict_item testItems[]={{PW_KEY_NODE_NAME,"alsa_output.test-sink"},
                                {PW_KEY_MEDIA_CLASS,"Audio/Sink"}};
    spa_dict testProps=SPA_DICT_INIT(testItems,2);
    pw_node_info testNode{};testNode.id=71;testNode.props=&testProps;
    on_node_info(&d,&testNode);
    check(d.desired_target.empty()&&d.target_name=="alsa_output.test-sink","late device not adopted");
    on_global_remove(&d,71);
    check(d.target_name=="alsa_output.analog","removed target did not fall back to present sink");
    // Exercise the real recovery function against a fake pw-link executable,
    // with no PipeWire server or physical audio changes. Empty graph models a
    // cold boot; keeping only FL models a lost right channel after resume.
    char directory[]="/tmp/v4w-route-recovery-XXXXXX";
    check(mkdtemp(directory)!=nullptr,"create isolated graph");
    const auto base=std::filesystem::path(directory);
    std::filesystem::create_symlink(std::filesystem::canonical("/proc/self/exe"),base/"pw-link");
    const auto graph=base/"graph.txt";{std::ofstream empty(graph);}
    const std::string previous_path=std::getenv("PATH")?std::getenv("PATH"):"";
    setenv("PATH",directory,1);setenv("V4W_TEST_GRAPH",graph.c_str(),1);
    d.sink_node_id=34;d.filter_node_id=36;d.target_node_id=SPA_ID_INVALID;
    d.target_name="headphones";d.desired_target.clear();
    d.input_linked=false;d.output_linked=false;
    recover_route_links(&d);
    check(d.input_linked&&d.output_linked,"never-connected stereo did not recover by exact names");
    const auto first_listing=link_listing();
    recover_route_links(&d);
    check(link_listing()==first_listing,"healthy graph reconnected duplicate links");
    {std::ofstream partial(graph);partial<<"v4w_filter:output_FL\n  |-> headphones:playback_FL\n";}
    d.output_linked=true;recover_route_links(&d);
    check(v4w::routing::missing_links(link_listing(),stereo).empty()&&d.output_linked,"missing right output not recovered");
    d.target_name=d.sink_name;d.target_node_id=d.sink_node_id;
    recover_route_links(&d);check(!d.output_linked,"self-target accepted as healthy output");
    setenv("PATH",previous_path.c_str(),1);unsetenv("V4W_TEST_GRAPH");
    std::cout<<"PASS: late devices, incremental identities, no self-routing, retry from false flags, missing FR repair and no duplicate links\n";
    return 0;
}catch(const std::exception &e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
