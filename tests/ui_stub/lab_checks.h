// SPDX-License-Identifier: Apache-2.0
#pragma once

static void test_laboratory(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1);
    tap(38,240);
    tick(120);
    assert(state.screen==LABORATORY && state.mic==MUTE);
    assert(pos[HOUSE]>0 && pos[MOVIE]<0 && pos[HOUSE]-pos[MOVIE]==WIDTH);
    tick(220);
    assert(visible[GSP_TOY_BIND_MOVIE] && !visible[GSP_TOY_BIND_HOUSE]);
    tap(120,194); tick(170);
    down(91,155); down(158,282); up(158,282);
    for (unsigned i=0;i<95;i++) tick(20);
    input=(input_t){FINISHED,state.token,0}; tick(1);
    assert(state.screen==LABORATORY);
    down(58,56); down(INT_MIN,INT_MAX); up(58,56); tick(160);
    down(58,56); up(180,245); tick(160);
    tap(58,56); tick(180);
    assert(state.screen==LABORATORY);
    tap(58,56); tick(130);
    assert(pos[HOUSE]>0 && pos[MOVIE]<0);
    tick(220);
    assert(state.screen==HOUSE);
    down(70,180); down(350,180); up(350,180); tick(350);
    assert(state.screen==LABORATORY);
    tap(58,56); tick(330);
    assert(state.screen==HOUSE);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}
