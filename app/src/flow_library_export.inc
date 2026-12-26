/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Portable companion files for a local library entry. The caller owns the
 * staging directories and discards them on any failure. */
static bool library_export_path(wchar_t *out,size_t cap,const wchar_t *dir,const wchar_t *name){
    size_t d=wcslen(dir),n=wcslen(name);
    if(!d||d>=cap||n>=cap-d)return false;
    wchar_t tail=dir[d-1];
    bool sep=tail==L'\\'||tail==L'/';
    if(!sep&&n>=cap-d-1)return false;
    wmemcpy(out,dir,d);
    if(!sep)out[d++]=L'\\';
    wmemcpy(out+d,name,n+1);
    return true;
}
static bool library_json_string(FILE *out,const wchar_t *text){
    enum { LIB_ESC_CAP=6*1024+9 };
    if(wcslen(text)>1024)return false;
    wchar_t escaped[LIB_ESC_CAP];
    char bytes[3*LIB_ESC_CAP];
    agent_json(escaped,LIB_ESC_CAP,text);
    int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,escaped,-1,bytes,(int)sizeof(bytes),NULL,NULL);
    return count>0&&fputc('"',out)!=EOF&&fwrite(bytes,1,(size_t)count-1,out)==(size_t)count-1&&fputc('"',out)!=EOF;
}
static void library_json_box(FILE *out,Box b){
    fprintf(out,"{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d}",b.x,b.y,b.w,b.h);
}
static const char *library_type_id(int type){
    static const char *kinds[]={NULL,"image_search","delay","click","ocr","key","key_chord",
        "type_text","move_pointer","path","scroll","click_pointer","position","android_back",
        "android_recents","loop","goto","block","block_end","paste_text"};
    if(type<IMAGE||type>PASTE_TEXT)return "unknown";
    return kinds[type];
}
static void library_branch(FILE *out,int target,bool when_found){
    const char *kind=target>0?"row":(when_found?target==-1:target==ON_MISS_NEXT)?"next":"stop";
    fprintf(out,"{\"kind\":\"%s\",\"stored_value\":%d",kind,target);
    if(target>0)fprintf(out,",\"row\":%d",target);
    fputc('}',out);
}
static void library_bmp_put(unsigned char *out,uint32_t n,int count){
    for(int i=0;i<count;i++)out[i]=(unsigned char)(n>>(8*i));
}
static bool library_export_bmp(const wchar_t *path,Box box,const uint32_t *pixels){
    if(box.w<1||box.w>SZ||box.h<1||box.h>SZ||!pixels)return false;
    const unsigned stride=((unsigned)box.w*3+3)&~3u;
    unsigned char header[54]={0},row[SZ*3+3]={0};
    header[0]='B';header[1]='M';
    library_bmp_put(header+2,54+stride*box.h,4);library_bmp_put(header+10,54,4);
    library_bmp_put(header+14,40,4);library_bmp_put(header+18,(uint32_t)box.w,4);
    library_bmp_put(header+22,(uint32_t)box.h,4); // conventional bottom-up BMP
    library_bmp_put(header+26,1,2);library_bmp_put(header+28,24,2);
    library_bmp_put(header+34,stride*box.h,4);
    FILE *file=_wfopen(path,L"wb");
    if(!file)return false;
    bool ok=fwrite(header,1,sizeof(header),file)==sizeof(header);
    for(int y=box.h-1;ok&&y>=0;y--){
        for(int x=0;x<box.w;x++)library_bmp_put(row+3*x,pixels[y*box.w+x],3);
        ok=fwrite(row,1,stride,file)==stride;
    }
    return fclose(file)==0&&ok;
}

static bool library_export_metadata(const Flow *g,const wchar_t *title,const wchar_t *logic_dir,const wchar_t *images_dir){
    if(!g||!g->s||g->n<1||!title||!logic_dir||!images_dir)return false;
    wchar_t json_path[2048],bmp_path[2048];
    if(!library_export_path(json_path,2048,logic_dir,L"logica.json"))return false;
    size_t folder_end=wcslen(images_dir),folder_begin;
    while(folder_end&&(images_dir[folder_end-1]==L'/'||images_dir[folder_end-1]==L'\\'))folder_end--;
    for(folder_begin=folder_end;folder_begin&&images_dir[folder_begin-1]!=L'/'&&images_dir[folder_begin-1]!=L'\\';folder_begin--){}
    if(folder_begin==folder_end||folder_end-folder_begin>950)return false;
    wchar_t image_folder[951];
    wmemcpy(image_folder,images_dir+folder_begin,folder_end-folder_begin);
    image_folder[folder_end-folder_begin]=0;
    int *owners=g->collection?malloc((size_t)g->n*sizeof(*owners)):NULL;
    if(g->collection&&!owners)return false;
    FILE *out=_wfopen(json_path,L"wb");
    if(!out){free(owners);return false;}
    bool ok=fputs("{\n  \"schema\":\"scrcpy-j5-library-logic\",\n  \"version\":1,\n  \"title\":",out)!=EOF&&
            library_json_string(out,title);
    fprintf(out,",\n  \"collection\":%s,\n  \"canvas\":{\"width\":%d,\"height\":%d},\n"
                "  \"row_numbering\":\"one_based_includes_structural_rows\",\n"
                "  \"asset_paths_relative_to\":\"bank_images_directory\",\n"
                "  \"coordinate_units\":{\"points_and_regions\":\"canvas_grid_pixels\",\"click_offsets\":\"native_frame_pixels\"},\n"
                "  \"image_directory\":",g->collection?"true":"false",g->w,g->h);
    ok=ok&&library_json_string(out,image_folder);
    fputs(",\n  \"steps\":[\n",out);
    int depth=0;
    for(int i=0;ok&&i<g->n;i++){
        const Step *s=&g->s[i];int row=i+1;
        int owner=depth?owners[depth-1]:0;
        if(i)fputs(",\n",out);
        fprintf(out,"    {\"row\":%d,\"type_id\":%d,\"type\":\"%s\",\"kind\":",row,s->type,library_type_id(s->type));
        ok=library_json_string(out,kind(s->type));
        fputs(",\"name\":",out);ok=ok&&library_json_string(out,s->name);
        fputs(",\"observations\":",out);ok=ok&&library_json_string(out,s->observation);
        fputs(",\"text\":",out);ok=ok&&library_json_string(out,s->text);
        fprintf(out,",\"parent_block_row\":%d,\"mode_id\":%d,\"action_id\":%d,\"alignment_id\":%d,"
                    "\"tolerance\":%d,\"time_value\":%d,\"time_unit_id\":%d,\"wait_before_click_ms\":%d,"
                    "\"jitter_radius_px\":%d,\"direction_id\":%d,\"drag_flags\":%d",
                    owner,s->mode,s->act,s->align,s->tol,s->ms,s->unit,s->before_click_ms,s->jitter,s->dir,s->drag_flags);
        if(s->type==SCROLL)fprintf(out,",\"scroll_ticks\":%d",s->ms);
        else fprintf(out,",\"duration_ms\":%d",s->ms);
        fputs(",\"position_name_x\":",out);ok=ok&&library_json_string(out,s->vx);
        fputs(",\"position_name_y\":",out);ok=ok&&library_json_string(out,s->vy);
        fputs(",\"point_a\":",out);library_json_box(out,s->xy);
        fputs(",\"point_b_or_offset\":",out);library_json_box(out,s->other);
        if(s->type==CLICK&&click_delta(s->mode))
            fprintf(out,",\"click_offset_px\":{\"x\":%d,\"y\":%d}",s->other.x,s->other.y);
        fputs(",\"search_region\":",out);
        if(fullbox(s->roi))fputs("null",out);else library_json_box(out,s->roi);
        fputs(",\"on_found\":",out);library_branch(out,s->yes,true);
        fputs(",\"on_missing\":",out);library_branch(out,s->no,false);
        fprintf(out,",\"stored_yes\":%d,\"stored_no\":%d",s->yes,s->no);
        if(s->type==GO_TO)fprintf(out,",\"goto_row\":%d",s->yes);
        if(s->type==BLOCK)fprintf(out,",\"block_end_row\":%d,\"expanded\":%s",s->loop_last,s->dir?"true":"false");
        if(s->type==BLOCK_END)fprintf(out,",\"block_start_row\":%d",owner);
        if(s->type==LOOP)fprintf(out,",\"loop\":{\"first_row\":%d,\"last_row\":%d,\"count\":%d,\"after_mode_id\":%d}",
                                      s->loop_first,s->loop_last,s->loop_count,s->mode);
        fputs(",\"target_file\":",out);ok=ok&&library_json_string(out,s->type==GO_TO||s->type==LOOP?s->loop_file:L"");
        fputs(",\"keys_windows_vk\":[",out);
        for(int j=0;j<s->nk&&j<8;j++)fprintf(out,j?",%d":"%d",s->keys[j]);
        fputs("],\"images\":[",out);
        for(int j=0,assets=0;ok&&s->type==IMAGE&&j<IMAGE_SLOTS;j++){
            Box clip=image_template(s,j);
            if(fullbox(clip))continue;
            wchar_t name[72],relative[1024];
            int n=swprintf(name,72,L"%06d_IMG%d.bmp",row,j+1);
            int rn=n>0?swprintf(relative,1024,L"%ls/%ls",image_folder,name):-1;
            if(rn<0||(size_t)rn>=1024||!library_export_path(bmp_path,2048,images_dir,name)||
               !library_export_bmp(bmp_path,clip,image_pixels(s,j))){ok=false;break;}
            fprintf(out,assets++?",{\"slot\":%d,\"file\":" : "{\"slot\":%d,\"file\":",j+1);
            ok=library_json_string(out,relative);
            fputs(",\"source_crop\":",out);library_json_box(out,clip);fputc('}',out);
        }
        fputs("]}",out);
        if(owners&&s->type==BLOCK)owners[depth++]=row;
        else if(depth&&s->type==BLOCK_END)depth--;
        if(ferror(out))ok=false;
    }
    if(fputs("\n  ]\n}\n",out)==EOF)ok=false;
    free(owners);
    return fclose(out)==0&&ok;
}
