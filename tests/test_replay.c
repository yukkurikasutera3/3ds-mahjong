#include <stdio.h>
#include <string.h>
#include "replay.h"
/* リプレイ保存/読み込みとCPU強さ段階の回帰テスト */
int main(void){
 static MjReplay r,r2; MjGame g; MjgRules rules; int i,seed;
 memset(&rules,0,sizeof(rules)); rules.naki=MJG_NAKI_ARI; rules.dora_display=1; rules.aka_total=1; rules.cpu_level=MJG_CPU_ONI;
 mjg_setup_rules(&g,MJ_SUIT_SOU,0,12345,&rules);
 mj_replay_begin(&r,&g,1700000000LL);
 mj_replay_snapshot(&r,&g,"開始");
 mj_replay_snapshot(&r,&g,"同一盤面は増えない");
 for(i=0;i<200 && g.phase!=MJG_PHASE_OVER;i++){
   if(g.phase==MJG_PHASE_RON_CHECK){ int cs; MjgCallAction a=mjg_cpu_call_decision(&g,&cs);
     if(a==MJG_ACT_RON) mjg_do_ron(&g); else if(a==MJG_ACT_PON) mjg_do_pon(&g);
     else if(a==MJG_ACT_CHI) mjg_do_chi(&g,cs); else if(a==MJG_ACT_KAN) mjg_do_kan_open(&g);
     else mjg_decline_call(&g);
   } else {
     MjEvalResult res;
     if(mjg_can_tsumo(&g,&res)) mjg_do_tsumo(&g);
     else if(mjg_can_riichi(&g) && mjg_cpu_should_riichi(&g)){int d; mjg_declare_riichi(&g,&d);}
     else if(g.riichi[g.turn]){ if(!mjg_discard(&g,g.drawn_tile)) break; }
     else {int d=mjg_cpu_discard_decision(&g); if(d<0||!mjg_discard(&g,d)) break;}
   }
   if(mj_replay_snapshot(&r,&g,"手")){
     if(g.last_discarder==0){r.steps[r.step_count-1].eval_match=1;r.steps[r.step_count-1].eval_actual=g.last_discard;r.steps[r.step_count-1].eval_recommended=g.last_discard;}
   }
 }
 mj_replay_finish(&r,&g,1,g.winner==0,g.winner==1,0);
 printf("steps=%d winner=%d rate=%d\n",r.step_count,g.winner,mj_replay_match_rate(&r,NULL,NULL));
 if(!mj_replay_save(&r,"test_replay_data.txt")){puts("save fail");return 1;}
 if(!mj_replay_load(&r2,"test_replay_data.txt")){puts("load fail");return 1;}
 printf("loaded steps=%d cpu=%d ts=%lld final=%lld rate=%d label=%s\n",r2.step_count,r2.cpu_level,r2.timestamp,(long long)r2.final_scores[0].lo,mj_replay_match_rate(&r2,NULL,NULL),r2.steps[0].label);
 if(r2.step_count!=r.step_count) return 2;
 if(memcmp(r.steps[1].hands,r2.steps[1].hands,sizeof(r.steps[1].hands))) return 3;
 if(memcmp(r.steps[r.step_count-1].discards,r2.steps[r2.step_count-1].discards,sizeof(r.steps[0].discards))) return 4;
 /* summary */
 { static MjReplay s; if(!mj_replay_load_summary(&s,"test_replay_data.txt")) return 5; printf("summary steps=%d\n",s.step_count); }
 /* cpu levels smoke */
 for(seed=0;seed<4;seed++){ rules.cpu_level=seed; mjg_setup_rules(&g,MJ_SUIT_SOU,0,999,&rules); printf("level %d discard %d riichi %d\n",seed,mjg_cpu_discard_decision(&g),mjg_cpu_should_riichi(&g)); }
 puts("OK"); return 0;
}
