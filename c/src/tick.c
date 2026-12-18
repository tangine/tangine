#include "internal.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

static toulmin_status rates(toulmin_rule *r,toulmin_rule *t,double rate,double recovery,double lo,double hi,bool grow){
    if (!r || !t || r->graph!=t->graph || !(rate>=0 && rate<=1 && recovery>=0 && recovery<=1)) return TOULMIN_ERR_INVALID_ARG;
    for(size_t i=r->graph->n_defeats;i--;){
        toulmin_defeat_edge *d=&r->graph->defeats[i];
        if(d->from_idx!=r->idx || d->to_idx!=t->idx) continue;
        if(d->configured || !(lo>=0 && lo<=d->force && d->force<=hi && hi<=2)) return TOULMIN_ERR_INVALID_ARG;
        d->configured=true; d->decay=grow?-rate:rate; d->recovery=recovery; d->lower=lo; d->upper=hi;
        return TOULMIN_OK;
    }
    return TOULMIN_ERR_INVALID_ARG;
}
toulmin_status toulmin_rule_weaken(toulmin_rule *r,toulmin_rule *t,double rate,double recovery,double lo){
    return rates(r,t,rate,recovery,lo,1,false);
}
toulmin_status toulmin_rule_strengthen(toulmin_rule *r,toulmin_rule *t,double rate,double recovery,double hi){
    return rates(r,t,rate,recovery,0,hi,true);
}
typedef toulmin_value V;
static V *get(V *m,const char *k){ V *v=NULL; toulmin_value_map_get(m,k,&v); return v; }
static bool put(V *m,const char *k,V *v){return v && !toulmin_value_map_set(m,k,v);}
static bool number(V *m,const char *k,double v){return put(m,k,toulmin_value_float(v));}

static toulmin_status one(toulmin_context *parent,const toulmin_tick_case *tc,V *snapshot,V *pending,double *stop){
    toulmin_graph g=*tc->graph;
    V *prior=get(snapshot,g.name),*forces=get(prior,"next_forces");
    toulmin_eval_option o=toulmin__resolve_option(&tc->options);
    toulmin_status st=TOULMIN_ERR_NOMEM;
    toulmin_context *ctx=toulmin__child(parent);
    if(!ctx)return st;
    toulmin__store_judgments(ctx,toulmin_value_retain(snapshot));
    V *next=toulmin_value_list(), *trace=o.trace?toulmin_value_map():NULL, *edges=o.trace?toulmin_value_list():NULL;
    toulmin_results *results=NULL;
    toulmin_eval_state es;
    g.defeats=calloc(g.n_defeats+1,sizeof *g.defeats);
    if(!g.defeats || !next || (o.trace && (!trace||!edges)))goto done;
    for(size_t i=0;i<g.n_defeats;i++){
        g.defeats[i]=tc->graph->defeats[i];
        if(g.defeats[i].configured && toulmin_value_len(forces)==g.n_defeats)
            g.defeats[i].force=toulmin_value_as_float(toulmin_value_list_at(forces,i));
    }
    st=toulmin__evaluate_internal(&g,ctx,o,false,&results,&es);
    if(st)goto done;
    toulmin__results_adopt_evidence(results,&es);
    st=TOULMIN_ERR_NOMEM;
    for(size_t i=0;i<g.n_defeats;i++){
        toulmin_defeat_edge d=g.defeats[i];
        double base=tc->graph->defeats[i].force, a=es.has_verdict[d.from_idx]?fmax(0,es.verdict[d.from_idx]):0;
        double f=d.configured?fmin(d.upper,fmax(d.lower,d.force*(1-d.decay*a)+d.recovery*(base-d.force))):base;
        V *value=toulmin_value_float(f);
        if(!value || toulmin_value_list_append(next,value))goto release;
        if(o.trace && d.configured){
            V *e=toulmin_value_map();
            if(!e || !put(e,"source",toulmin_value_string(g.rules[d.from_idx].name)) ||
               !put(e,"target",toulmin_value_string(g.rules[d.to_idx].name)) ||
               !number(e,"base",base)||!number(e,"current",d.force)||!number(e,"activation",a)||!number(e,"next",f)){
                toulmin_value_release(e);goto release;
            }
            if(toulmin_value_list_append(edges,e))goto release;
        }
    }
    st=toulmin__record_judgment(ctx,g.name,results);
    if(st)goto release;
    st=TOULMIN_ERR_NOMEM;
    V *record=get(ctx->get(ctx,"judgments"),g.name);
    double previous=toulmin_value_as_float(get(prior,"verdict")),raw=toulmin_value_as_float(get(record,"verdict"));
    double retained=o.retention*previous+(1-o.retention)*raw;
    if(!number(record,"verdict",retained)||!number(toulmin_value_list_at(get(record,"results"),0),"verdict",retained)||
       !put(record,"next_forces",toulmin_value_retain(next)))goto release;
    if(o.trace && (!number(trace,"previous",previous)||!number(trace,"raw",raw)||!number(trace,"retained",retained)||
       !put(trace,"edges",toulmin_value_retain(edges))||!put(record,"tick_trace",toulmin_value_retain(trace))))goto release;
    if(!put(pending,g.name,toulmin_value_retain(record)))goto release;
    if(stop)*stop=retained;
    st=TOULMIN_OK;
release:
    toulmin__eval_state_free(&es);
done:
    toulmin_results_destroy(results);
    free(g.defeats);
    toulmin_value_release(next); toulmin_value_release(trace); toulmin_value_release(edges);
    toulmin_map_context_destroy(ctx);
    return st;
}

toulmin_status toulmin_tick(toulmin_context *ctx,const toulmin_tick_case *cases,size_t n,const toulmin_tick_case *stops,size_t m,double *out){
    if(!ctx||!cases||!stops||!n||!m||!out||n>SIZE_MAX-m)return TOULMIN_ERR_INVALID_ARG;
    V *old=ctx->get(ctx,"judgments");
    if(old && toulmin_value_kind_of(old)!=TOULMIN_VALUE_MAP)return TOULMIN_ERR_INVALID_ARG;
    V *snap=old?toulmin__value_map_copy(old):toulmin_value_map(), *pending=NULL;
    toulmin_status st=TOULMIN_ERR_NOMEM;
    if(!snap)return st;
    for(size_t i=0;i<n+m;i++){
        toulmin_graph *g=i<n?cases[i].graph:stops[i-n].graph;
        if(!g||!g->name||!*g->name){st=TOULMIN_ERR_INVALID_ARG;goto done;}
        for(size_t j=0;j<i;j++)if(!strcmp(g->name,(j<n?cases[j].graph:stops[j-n].graph)->name)){st=TOULMIN_ERR_INVALID_ARG;goto done;}
        if(!get(snap,g->name)){
            V *r=toulmin_value_map();
            if(!r||!number(r,"verdict",0)||!put(r,"results",toulmin_value_list())){toulmin_value_release(r);goto done;}
            if(!put(snap,g->name,r))goto done;
        }
    }
    for(int phase=0;phase<2;phase++){
        pending=toulmin__value_map_copy(snap);
        if(!pending){st=TOULMIN_ERR_NOMEM;goto done;}
        for(size_t i=0;i<(phase?m:n);i++){
            st=one(ctx,phase?stops+i:cases+i,snap,pending,phase?out+i:NULL);
            if(st)goto done;
        }
        toulmin_value_release(snap);snap=pending;pending=NULL;
    }
    toulmin__store_judgments(ctx,snap);snap=NULL;
done:
    toulmin_value_release(snap);toulmin_value_release(pending);return st;
}
