module tb_display;
    reg  [7:0] a, b;
    wire [7:0] y;
    assign y = a & b;

    initial begin
        a = 8'h0F;
        b = 8'hFF;
        $display("a=%h b=%h y=%h", a, b, y);
        a = 8'h55;
        #10;
        $display("a=%h y=%h", a, y);
        $finish;
    end
endmodule
