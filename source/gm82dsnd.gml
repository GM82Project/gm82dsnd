// internals ----------------------------------------------------------------//


#define __gm82dsound_gml_init
    globalvar __gm82dsound_version; __gm82dsound_version=010
    
    object_event_add(gm82core_object,ev_step,ev_step_end,"__dsound_update(1000/room_speed)")
    object_event_add(gm82core_object,ev_other,ev_room_end,"__dsound_roomend()")
    
    globalvar __dsound_error_str,__dsound_map,__dsound_rev_map,__dsound_prs_map,__dsound_search_dir;
    
    __dsound_error_str[1]="Generic DirectSound error. Please tell renex about this."
    __dsound_error_str[2]="Non-existing sound or instance index."
    __dsound_error_str[3]="Failure loading sound data from file or buffer."
    __dsound_error_str[4]="No more space to add sounds (100000 sounds). Check if you have a memory leak, otherwise if this is happening due to external asset loading, please enable dsound_reuse_sound_ids using sound_settings."
    
    __dsound_map=ds_map_create()
    __dsound_rev_map=ds_map_create()
    __dsound_prs_map=ds_map_create()
    __dsound_search_dir=""


#define __dsound_roomend
    //stop all non-persistent instances
    __dsound_stop_nonpersist()


#define __dsound_name_parser
    //(index,funcname,noerror)
    //converts a string name to sound index,
    //for "filename" sound id support à la 8.2 Sound
    
    if (is_string(argument0)) {
        if (ds_map_exists(__dsound_map,argument0)) return ds_map_find_value(__dsound_map,argument0)
        if (!argument2) __dsound_error(argument1,"Sound name ("+string(argument0)+") doesn't exist.")
        return noone
    }
    
    if (!sound_exists(argument0)) {
        if (!argument2) __dsound_error(argument1,"Sound index ("+string(argument0)+") doesn't exist.")
        return noone
    }
    
    return argument0


#define __dsound_error_effects
    show_error("8.2 DirectSound error: Effects are not available. Please use Filters.",false)


#define __dsound_error
    show_error("8.2 DirectSound error: "+chr(13)+chr(10)+"In function "+argument0+": "+argument1,0)


// settings -----------------------------------------------------------------//


#define sound_global_volume
    ///sound_global_volume(value)
    
    __dsound_glob_vol(argument0)


#define sound_background_tempo
    ///sound_background_tempo(factor)
    //TODO


#define sound_settings
    ///sound_settings(setting,value)
    //Changes extension configuration. Most settings are on by default. Turning all settings off emulates vanilla Game Maker behavior.
    //dsound_use_linear_volume - Game Maker's volume scale is a logarithmic attenuation value, from 30 to 100, where half loudness is somewhere around 85, and 60 is inaudible. Our extension instead uses a more intuitive linear volume scale where 50 is half as loud, and 0 is inaudible. If your project uses logarithmic volume, you can disable this option to restore the vanilla volume scale. Note that the volume value from the slider in the sound resource window is always logarithmic.
    //dsound_use_scheduler - Game maker sound functions act immediately upon call. Sometimes this is undesirable, such as when you want to play a sound and then immediately change the settings for it somewhere else within the same frame - if your game is laggy, you could hear a spike as the sound plays at full volume for a very short period of time. In order to mitigate this, our extension uses a system where newly played sounds and changes to sound instances are only executed once per step, in a way where sound operations are more consistent and predictable. Turning this option off will instead apply sound operations immediately.
    //dsound_reuse_sound_ids - Normally, Game Maker assigns incrementing ids to newly added sounds, but this means you will eventually run out of space for sounds at 100000 where our extension's instance ids start. Here we provide an option to reuse dead sound indexes for newly added resources. If your code is not designed to handle that, you can disable this option to use incrementing ids only and leave deleted sounds permanently deleted. Additionally, sound resource id 0 is never used.
    //dsound_layer_music - Allows stacking of background music layers. Disabled by default.
    
    __dsound_settings(argument0,argument1)


#define sound_set_search_directory
    ///sound_set_search_directory(dir)
    
    __dsound_search_dir=string_replace_all(string(argument0),"/","\")
    if (__dsound_search_dir!="")
        if (!string_ends_with(__dsound_search_dir,"\"))
            __dsound_search_dir+="\"


//adding sounds -------------------------------------------------------------//


#define sound_add
    ///sound_add(fname,kind,preload)
    
    var __index,__name;
    
    if (!file_exists(argument0)) {
        __dsound_error("sound_add","File ("+string(argument0)+") doesn't exist.")
        return noone
    }
    
    if (argument1<0 or argument1>7) {
        __dsound_error("sound_add","Invalid kind ("+string(argument1)+").")
        return noone
    }
    
    if (__dsound_search_dir!="")
        __index=__dsound_add_file(__dsound_search_dir+argument0,argument1)
    else
        __index=__dsound_add_file(argument0,argument1)
    
    if (__index<0) {
        __dsound_error("sound_add",__dsound_error_str[-__index])
        return noone
    } else {
        __name=filename_change_ext(filename_name(argument0),"")
        ds_map_add(__dsound_map,__name,__index)
        ds_map_add(__dsound_rev_map,__index,__name)
    }
    
    return __index


#define sound_add_ext
    ///sound_add_ext(fname,kind,name,vol,pan,pitch,persistent)
    //Adds a sound, and sets its internal name and properties.
    
    var __snd;
    
    if (!file_exists(argument0)) {
        __dsound_error("sound_add_ext","File ("+string(argument0)+") doesn't exist.")
        return noone
    }
    
    if (argument1<0 or argument1>7) {
        __dsound_error("sound_add_ext","Invalid kind ("+string(argument1)+").")
        return noone
    }
    
    __snd=sound_add(argument0,argument1,1)
    
    sound_set_properties(__snd,argument3,argument4,argument5,argument6)
    
    return __snd


#define sound_add_included
    ///sound_add_included(fname,kind)
    //Adds a sound from an included file.
    
    var __fname;
    
    if (argument1<0 or argument1>7) {
        __dsound_error("sound_add_included","Invalid kind ("+string(argument1)+").")
        return noone
    }    
    
    __fname=temp_directory+"\gm82\sound\"+argument0
    export_include_file_location(argument0,__fname)
    
    if (!file_exists(__fname)) {
        __dsound_error("sound_add_included","Included file ("+string(argument0)+") failed to export.")
        return noone
    }
    
    return sound_add(__fname,argument1,1)


#define sound_add_included_ext
    ///sound_add_included_ext(fname,kind,name,vol,pan,pitch,persistent)
    //Adds a sound from an included file.
    
    var __fname,__snd;
    
    if (argument1<0 or argument1>7) {
        __dsound_error("sound_add_included_ext","Invalid kind ("+string(argument1)+").")
        return noone
    }     
    
    __fname=temp_directory+"\gm82\sound\"+argument0
    export_include_file_location(argument0,__fname)
    
    if (!file_exists(__fname)) {
        __dsound_error("sound_add_included_ext","Included file ("+string(argument0)+") failed to export.")
        return noone
    }
    
    __snd=sound_add(__fname,argument1,1)
    
    sound_set_properties(__snd,argument3,argument4,argument5,argument6)
    
    return __snd


#define sound_add_directory
    ///sound_add_directory(dir,extension,kind)
    //TODO


#define sound_delete
    ///sound_delete(index)
    //TODO


#define sound_discard
    ///sound_discard(index)
    //TODO


#define sound_replace
    ///sound_replace(index,fname,kind,preload)
    //TODO


#define sound_restore
    ///sound_restore(index)
    //TODO


// getters and setters ------------------------------------------------------//


#define sound_exists
    ///sound_exists(ind)
    
    if (is_string(argument0)) {
        return ds_map_exists(__dsound_map,argument0)
    }
    return __dsound_exists(argument0)


#define sound_get_frequency
    ///sound_get_frequency(ind)

    return __dsound_getter(__dsound_name_parser(argument0,"sound_get_frequency",false),__dsound_etter_frequency)


#define sound_get_length
    ///sound_get_length(ind,[unit])
    
    var __snd,__len;
    
    __snd=__dsound_name_parser(argument0,"sound_get_length",false)    
    if (__snd<0) exit
    
    __len=__dsound_getter(__snd,__dsound_etter_length)
    
    if (argument_count<2) return __len/__dsound_getter(__snd,__dsound_etter_frequency)
    
    switch (argument1) {
        case unit_samples: return __len
        case unit_seconds: return __len/__dsound_getter(__snd,__dsound_etter_frequency)
        case unit_unitary: {__dsound_error("sound_get_length","unit_unitary is not valid for this function.") return noone}
        default: {__dsound_error("sound_get_length","("+string(argument1)+") is not a valid unit type.") return noone}
    }


#define sound_set_name
    ///sound_set_name(index,name)
    //index: old sound name, or resource index
    //name: new name to use
    //Renames a sound such that it can be addressed by the new name string.
    //TODO: only allow sound index
    
    var __index,__name;
    
    __index=__dsound_name_parser(argument0,"sound_set_name",false)
    
    if (__index!=noone) {    
        __name=ds_map_find_value(__dsound_rev_map,__index)
        
        if (ds_map_exists(__dsound_map,string(argument1))) {
            __dsound_error("sound_set_name","Trying to rename sound ("+__name+"), but new name ("+argument1+") already exists.")
            exit
        }
        
        ds_map_delete(__dsound_map,__name)
        ds_map_delete(__dsound_rev_map,__index)
        
        __name=string(argument1)
        ds_map_add(__dsound_map,__name,__index)
        ds_map_add(__dsound_rev_map,__index,__name)
    }


#define sound_get_name
    ///sound_get_name(ind)
    
    if (is_string(argument0)) {
        if (ds_map_exists(__dsound_map,argument0))
            return argument0
    } else {
        if (ds_map_exists(__dsound_rev_map,argument0))
            return ds_map_find_value(__dsound_rev_map,argument0)
    }
    return ""


#define sound_set_kind
    ///sound_set_kind(index,kind)
    //Changes the kind of a sound.
    //Note that this function is not valid for an instance, and will stop all instances of that sound.
    
    var __snd;__snd=__dsound_name_parser(argument0,"sound_set_kind",false)
    
    if (__snd>=100000 or !sound_exists(__snd)) {
        __dsound_error("sound_set_kind","Index ("+string(argument0)+") is not a valid sound type.")
        exit
    }
    
    sound_stop(__snd)
    __dsound_setter(__snd,__dsound_etter_kind,argument1)


#define sound_get_kind
    ///sound_get_kind(ind)  
    
    return __dsound_getter(__dsound_name_parser(argument0,"sound_get_kind",false),__dsound_etter_kind)


#define sound_get_preload
    ///sound_get_preload(ind)
    
    return __dsound_getter(__dsound_name_parser(argument0,"sound_get_preload",false),__dsound_etter_preload)


#define sound_volume
    ///sound_volume(index,value)
    
    __dsound_setter(__dsound_name_parser(argument0,"sound_volume",false),__dsound_etter_volume,argument1)


#define sound_get_volume
    ///sound_get_volume(ind)
    
    return __dsound_getter(__dsound_name_parser(argument0,"sound_get_volume",false),__dsound_etter_volume)


#define sound_pan
    ///sound_pan(index,value)
    
    __dsound_setter(__dsound_name_parser(argument0,"sound_pan",false),__dsound_etter_pan,argument1)


#define sound_get_pan
    ///sound_get_pan(ind)
    
    return __dsound_getter(__dsound_name_parser(argument0,"sound_get_pan",false),__dsound_etter_pan)


#define sound_pitch
    ///sound_pitch(index,value)
    //Pitch is a multiplier for the playback speed, from -1000x to 1000x.
    //If pitch shifting introduces undesirable sound glitches, you can mitigate
    //it by changing your sound to use one of the 4 extra kinds, and then set
    //the mixer precision of that kind to mixer_precision_high or ultra.
    
    __dsound_setter(__dsound_name_parser(argument0,"sound_pitch",false),__dsound_etter_pitch,argument1)


#define sound_get_pitch
    ///sound_get_pitch(ind)
    
    return __dsound_getter(__dsound_name_parser(argument0,"sound_get_pitch",false),__dsound_etter_pitch)


#define sound_set_properties
    ///sound_set_properties(index,vol,pan,pitch,persistent)
    //Sets all properties of a sound at once.
    
    if (!sound_exists(argument0)) {
        __dsound_error("sound_set_properties","Sound ("+string(argument0)+") doesn't exist.")
        exit
    }
    
    sound_set_name(argument0,argument1)
    sound_volume(argument0,argument2)
    sound_pan(argument0,argument3)
    sound_pitch(argument0,argument4)
    sound_set_persistent(argument0,argument5)


#define sound_set_loop
    ///sound_set_loop(index,start,end,count,unit)
    //index: sound instance
    //start: start of the looping region
    //end: end of the looping region
    //count: number of loops
    //unit: one of the unit_ constants
    //Sets the loop points to use when looping a sound.
    //You can pass in 'noone' or a negative value for the endpoint to use the end of the file.
    //Pass 0 for the count to loop infinitely.

    var __snd,__samples,__rcp,__a,__b;
    
    __snd=__dsound_name_parser(argument0,"sound_set_loop",false)
    if (__snd<0) exit
    
    __samples=sound_get_length(__snd,unit_samples)
    __freq=sound_get_frequency(__snd)
    
    switch (argument4) {
        case unit_samples: {
            __a=round(argument1)
            __b=round(argument2)
        }break
        case unit_seconds: {
            __a=round(argument1*__freq)
            __b=round(argument2*__freq)
        }break
        case unit_unitary: {
            __a=round(argument1*__samples)
            __b=round(argument2*__samples)
        }break
        default: {__dsound_error("sound_set_loop","("+string(argument4)+") is not a valid unit type.") return noone}
    }
    
    if (argument2<=argument1)
        __b=__samples
    
    __dsound_loopsetter(
        __snd,
        clamp(__a,0,__samples),
        clamp(__b,0,__samples),
        max(0,argument3)
    )


#define sound_get_loop_a
    ///sound_get_loop_a(ind,unit)
    
    var __snd;
    
    __snd=__dsound_name_parser(argument0,"sound_get_loop_a",false)
    if (__snd<0) return noone
    
    __samp=__dsound_getter(__snd,__dsound_etter_loopa)
    
    switch (argument1) {
        case unit_samples: return __samp
        case unit_seconds: return __samp/__dsound_getter(__snd,__dsound_etter_frequency)
        case unit_unitary: return __samp/__dsound_getter(__snd,__dsound_etter_length)
        default: {__dsound_error("sound_get_loop_a","("+string(argument1)+") is not a valid unit type.") return noone}
    }


#define sound_get_loop_b
    ///sound_get_loop_b(ind,unit)
    
    var __snd;
    
    __snd=__dsound_name_parser(argument0,"sound_get_loop_b",false)
    if (__snd<0) return noone
    
    __samp=__dsound_getter(__snd,__dsound_etter_loopb)
    
    switch (argument1) {
        case unit_samples: return __samp
        case unit_seconds: return __samp/__dsound_getter(__snd,__dsound_etter_frequency)
        case unit_unitary: return __samp/__dsound_getter(__snd,__dsound_etter_length)
        default: {__dsound_error("sound_get_loop_b","("+string(argument1)+") is not a valid unit type.") return noone}
    }


#define sound_get_loop_count
    ///sound_get_loop_count(index)
    var __snd;
    
    __snd=__dsound_name_parser(argument0,"sound_get_loop_count",false)
    if (__snd<0) return noone
    
    return __dsound_getter(__snd,__dsound_etter_loopc)


// play control -------------------------------------------------------------//


#define sound_play
    ///sound_play(index)   
    
    return __dsound_play(__dsound_name_parser(argument0,"sound_play",false),0,1,0,1,0)


#define sound_loop
    ///sound_loop(index)
    
    return __dsound_play(__dsound_name_parser(argument0,"sound_loop",false),1,1,0,1,0)


#define sound_play_ext
    ///sound_play_ext(index,vol,pan,pitch,paused,single)
    
    var __snd;
    
    __snd=__dsound_name_parser(argument0,"sound_play_ext",false)
    
    if (argument5) __dsound_stop(__snd)
    return __dsound_play(__snd,0,argument1,argument2,argument3,argument4)


#define sound_loop_ext
    ///sound_loop_ext(index,vol,pan,pitch,paused,single)
    
    var __snd;
    
    __snd=__dsound_name_parser(argument0,"sound_loop_ext",false)
    
    if (argument5) __dsound_stop(__snd)
    return __dsound_play(__snd,1,argument1,argument2,argument3,argument4)


#define sound_play_single
    ///sound_play_single(index)
    //Plays a sound, ensuring only one copy of it is playing at a time.
    
    sound_stop(argument0)
    return sound_play(argument0)


#define sound_loop_single
    ///sound_loop_single(index)
    //Loops a sound, ensuring only one copy of it is playing at a time.
    
    sound_stop(argument0)
    return sound_loop(argument0)


#define sound_set_pos
    ///sound_set_pos(index,pos,unit)
    
    var __snd,__pos;
    
    __snd=__dsound_name_parser(argument0,"sound_set_pos",false)
    if (__snd<100000) return noone
    
    switch (argument2) {
        case unit_samples: __pos=argument1 break
        case unit_seconds: __pos=argument1*__dsound_getter(__snd,__dsound_etter_frequency) break
        case unit_unitary: __pos=argument1*__dsound_getter(__snd,__dsound_etter_length) break
        default: {__dsound_error("sound_set_pos","("+string(argument2)+") is not a valid unit type.") return noone}
    }
    
    __dsound_setter(__snd,__dsound_etter_position,__pos)


#define sound_get_pos
    ///sound_get_pos(index,unit)
    
    var __snd,__pos;
    
    __snd=__dsound_name_parser(argument0,"sound_get_pos",false)
    if (__snd<100000) return noone
    
    __pos=__dsound_getter(__snd,__dsound_etter_position)
    
    switch (argument1) {
        case unit_samples: return __pos break
        case unit_seconds: return __pos / __dsound_getter(__snd,__dsound_etter_frequency) break
        case unit_unitary: return __pos / __dsound_getter(__snd,__dsound_etter_length) break
        default: {__dsound_error("sound_get_pos","("+string(argument1)+") is not a valid unit type.") return noone}
    }

    
#define sound_set_persistent
    ///sound_set_persistent(index,persistent)
    
    var __index;
    __index=__dsound_name_parser(argument0,"sound_set_persistent",false)
    if (__index!=noone) {
        ds_map_set(__dsound_prs_map,__index,!!argument1)
    }


#define sound_fade
    ///sound_fade(index,value,time)
    if (argument2<=0) sound_volume(argument0,argument1)
    //TODO


#define sound_stop
    ///sound_stop(index)
    
    __dsound_stop(__dsound_name_parser(argument0,"sound_stop",true))


#define sound_stop_all
    ///sound_stop_all()

    __dsound_stop_all()


#define sound_isplaying
    ///sound_isplaying(index)
    //index: sound or instance index
    //When called on a sound index, returns if there is at least one active instance.
    //When called on an instance, returns 1 if the instance is playing, -1 if it's ending, and 0 if done/doesn't exist.
    //Instances can still be heard if they have an echo effect set on them, so if the main audio data is done but an effect is extending playtime, that's when -1 will be returned.
    
    if (argument0>=100000) return __dsound_insts(argument0)
    
    return min(1,__dsound_insts(__dsound_name_parser(argument0,"sound_isplaying",true)))


#define sound_get_instance_count
    //sound_get_instance_count(index)
    //index: sound index
    //Returns the number of instances of a sound.
    
    var __snd;
    __snd=__dsound_name_parser(argument0,"sound_get_instance_count",false)
    if (__snd<0) return noone
    return __dsound_insts(__snd)


#define sound_get_instance_list
    //sound_get_instance_list(index)
    //TODO


#define sound_background_instance
    ///sound_background_instance()
    //Returns the instance id of the currently playing background music, or noone if there isn't one.
    //If there are multiple layers of music currently active, the function returns the newest one.
    
    return __dsound_getbgid()


#define sound_background_crossfade
    ///sound_background_crossfade(time,index,volume,pan,pitch,loop)
    //Crossfades between two background music tracks over a specified time, in milliseconds.
    
    var __snd,__list,__i;
    
    if (!sound_exists(argument1)) {
        __dsound_error("sound_background_crossfade","Sound with index ("+string(argument1)+") doesn't exist.")
        return noone
    }
    
    __list=sound_kind_instance_list(kind_background)
    __i=0 repeat (ds_list_size(__list)) {
        sound_fade(ds_list_find_value(__list,__i),0,argument0)
    i+=1} ds_list_destroy(__list)
    
    if (argument5) __snd=sound_loop_ext(argument1,0,argument3,argument4,0,0)
    else __snd=sound_play_ext(argument1,0,argument3,argument4,0,0)
    
    sound_fade(__snd,argument2,argument0)
    
    return __snd


#define sound_background_switch
    ///sound_background_switch(time,index,volume,pan,pitch,loop)
    //Fades out the current background music then fades in the new one over a specified time, in milliseconds.
    //TODO


#define sound_pause
    ///sound_pause(index)
    //Pauses a sound instance. If a sound index is passed, all instances of the sound will be paused.
    __dsound_setpause(__dsound_name_parser(argument0,"sound_pause",false),1)


#define sound_resume
    ///sound_resume(index)
    //Resumes a sound instance. If a sound index is passed, all instances of the sound will be resumed.
    __dsound_setpause(__dsound_name_parser(argument0,"sound_resume",false),0)


#define sound_pause_all
    ///sound_pause_all()
    __dsound_setpause_all(1)

    
#define sound_resume_all
    //sound_resume_all()
    __dsound_setpause_all(0)


// kinds --------------------------------------------------------------------//


#define sound_kind_pause
    ///sound_kind_pause(kind)
    __dsound_setpause_kind(argument0,1)


#define sound_kind_resume
    ///sound_kind_resume(kind)
    __dsound_setpause_kind(argument0,0)


#define sound_kind_instance_list
    ///sound_kind_instance_list(kind)
    //Returns a ds_list with the instance ids of all active sounds of a kind.
    //Make sure to delete the ds_list after you're done with it.
    
    var __list;
    
    __list=ds_list_create()
    
    //TODO
    
    return __list


#define sound_kind_precision
    ///sound_kind_precision(kind, precision)
    //Sets the mixer precision to use when rendering audio of this kind, using the mixer_precision_ constants.
    //Background music is set to high by default, while sound effects are set to low.
    //Careful with higher precision modes since you can get cuts in the audio if too many high quality mixes are happening at the same time.
    //Ultra precision should only be used when audio quality is absolutely essential at very high pitch shifts like 50x or more.
    
    if (argument0<0 or argument0>=8) {
        __dsound_error("sound_kind_precision","Invalid kind ("+string(argument0)+")")
        exit
    }
    
    __dsound_kindprec(argument0,argument1)


#define sound_kind_volume
    ///sound_kind_volume(kind,volume)
    
    if (argument0<0 or argument0>=8) {
        __dsound_error("sound_kind_volume","Invalid kind ("+string(argument0)+")")
        exit
    }
    
    __dsound_kind_setter(argument0,__dsound_etter_volume,argument1)


#define sound_kind_pan
    ///sound_kind_pan(kind,pan)
    
    if (argument0<0 or argument0>=8) {
        __dsound_error("sound_kind_pan","Invalid kind ("+string(argument0)+")")
        exit
    }
    
    __dsound_kind_setter(argument0,__dsound_etter_pan,argument1)


#define sound_kind_pitch
    ///sound_kind_pitch(kind,pitch)
    
    if (argument0<0 or argument0>=8) {
        __dsound_error("sound_kind_pitch","Invalid kind ("+string(argument0)+")")
        exit
    }
    
    __dsound_kind_setter(argument0,__dsound_etter_pitch,argument1)


#define sound_kind_get_pan
    ///sound_kind_get_pan(kind)
    
    if (argument0<0 or argument0>=8) {
        __dsound_error("sound_kind_get_pan","Invalid kind ("+string(argument0)+")")
        exit
    }
    
    return __dsound_kind_getter(argument0,__dsound_etter_pan)


// 3d sounds ----------------------------------------------------------------//

#define sound_3d_set_sound_cone
    //TODO

#define sound_3d_set_sound_distance
    //TODO

#define sound_3d_set_sound_position
    //TODO

#define sound_3d_set_sound_velocity
    //TODO


// effects ------------------------------------------------------------------//


#define sound_kind_filter_set
    ///sound_kind_filter_set(kind,slot,filter,amount,options...)
    //kind: sound kind (0 - 7)
    //slot: filter slot (0 - 3)
    //filter: filter_ constants
    //amount: dry-wet mix (0.0 - 1.0)
    //options: filter-specific options
    //Sets a filter on a sound kind. Any sounds of this kind will have this filter applied to them.

    if (argument0<0 or argument0>7) {
        __dsound_error("sound_kind_filter_set","Invalid kind ("+string(argument0)+")")
        exit
    }
    if (argument1<0 or argument1>3) {
        __dsound_error("sound_kind_filter_set","Invalid filter slot ("+string(argument1)+")")
        exit
    }
    
    __dsound_kindsetfilter(argument1,argument0,argument2)


#define sound_filter_set
    ///sound_filter_set(index,slot,filter,amount,options...)
    //index: sound or instance
    //slot: filter slot (0 - 3)
    //filter: filter_ constants
    //amount: dry-wet mix (0.0 - 1.0)
    //options: filter-specific options
    //Sets a filter on a sound or instance. Any instances of a sound will have this filter applied to them.
    
    var __snd;
    __snd=__dsound_name_parser(argument0,"sound_filter_set",false)
    if (__snd<0) exit
    
    if (argument1<0 or argument1>3) {
        __dsound_error("sound_filter_set","Invalid filter slot ("+string(argument1)+")")
        exit
    }
    
    __dsound_setfilter(argument1,__snd,argument2)


#define sound_filter_clear
    ///sound_filter_clear(index)
    //index: sound or instance
    //Clears all filter slots from a sound or instance.
    __dsound_clearfilter(argument0)


#define sound_effect_chorus
    __dsound_error_effects()
#define sound_effect_compressor
    __dsound_error_effects()
#define sound_effect_echo
    __dsound_error_effects()
#define sound_effect_equalizer
    __dsound_error_effects()
#define sound_effect_flanger
    __dsound_error_effects()
#define sound_effect_gargle
    __dsound_error_effects()
#define sound_effect_reverb
    __dsound_error_effects()
#define sound_effect_set
    __dsound_error_effects()


// drag and drop overrides --------------------------------------------------//


#define action_sound
    if (argument1) sound_loop(argument0)
    else sound_play(argument0)


#define action_if_sound
    return sound_isplaying(argument0)


#define action_end_sound
    sound_stop(argument0)


//
//
