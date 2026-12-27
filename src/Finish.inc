struct Logo final : Button {
 Logo():Button("CCD v2"){
   setWantsKeyboardFocus(false);
   setMouseClickGrabsKeyboardFocus(false);
   setMouseCursor(MouseCursor::PointingHandCursor);
 }
 void paintButton(Graphics& g,bool over,bool)override{
   if(over){g.setColour(amber.withAlpha(.65f));g.fillRect(6,getHeight()-2,getWidth()-12,1);}
 }
} logo;
TooltipWindow tips{this,850};
void updateLogo(){
 logo.setTooltip(finishName(chrome::theme)+"   /   Click for "+finishName((chrome::theme+1)%3));
}
void setupLogo(){
 addAndMakeVisible(logo);logo.setBounds(20,7,128,50);updateLogo();
 style.finish->listeners.add(this);
 logo.onClick=[this]{
   if(!style.finish->advance())
     logo.setTooltip(finishName(chrome::theme)+" / Preference could not be saved");
 };
}
void finishChanged()override{
 // The user may be typing, dragging or editing a pattern. Keep the controls
 // and their callbacks in place, including the inactive search fields.
 style.recolour();
 deviceQuery.setColour(TextEditor::outlineColourId,chromeColour(chrome::tone(0xff3c53,0x4cadbd,0xad550d)));
 auto recolourText=[](TextEditor& editor,Colour hint){
   editor.setTextToShowWhenEmpty(editor.getTextToShowWhenEmpty(),hint);
   editor.applyColourToAllText(ink);
 };
 for(auto* field:{&deviceQuery,&soundQuery,&presetSearch,&clipSearch,&libraryQuery})
   recolourText(*field,muted);
 for(auto& child:items){
   if(auto* field=dynamic_cast<TextEditor*>(child.get()))
     recolourText(*field,faint);
   if(auto* slider=dynamic_cast<Slider*>(child.get())){
     bool horizontal=slider->getSliderStyle()==Slider::LinearHorizontal;
     slider->setColour(Slider::trackColourId,horizontal?mint.darker():amber);
     slider->setColour(Slider::thumbColourId,horizontal?mint:ink);
   }
   if(auto* l=dynamic_cast<Label*>(child.get());l&&l->isColourSpecified(Label::backgroundColourId)){
     l->setColour(Label::backgroundColourId,bg);l->setColour(Label::textColourId,muted);
   }
 }
 sendLookAndFeelChange();
 updateLogo();
 repaint();
}
